"""The file manager's action queue (INDEX's src/files_queue.hpp, vendor/index; ROADMAP 40): copy, move, trash, delete, restore, extract
and compress as queued jobs that never write over anything unasked. Driven without a window (zoria-files --run-ops),
in a temporary directory with a Trash of its own; nothing of yours is touched."""
import json
import os
import subprocess
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FILES = Path(os.environ.get("ZORIA_FILES_BIN") or ROOT / "bin/zoria-files")      # another build of it (one with sanitizers), when asked


def setUpModule():
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "files"], check=True)


class Box:
    """A temporary home for one test: folders a and b, a Trash, and the queue run on a list of jobs."""

    def __init__(self, tmp):
        self.tmp = Path(tmp)
        self.a, self.b, self.data = self.tmp / "a", self.tmp / "b", self.tmp / "data"
        for d in (self.a, self.b, self.data):
            d.mkdir()
        self.trash = self.data / "Trash"
        self.drives = ""

    def run(self, *ops, chunk=None):
        spec = self.tmp / "ops.json"
        spec.write_text(json.dumps({"ops": list(ops)}))
        # no real drive's Trash is ever used: only the folders a test names in self.drives count as drives
        env = dict(os.environ, XDG_DATA_HOME=str(self.data), HOME=str(self.tmp), QT_QPA_PLATFORM="offscreen", ZORIA_FILES_DRIVES=self.drives)
        if chunk:
            env["ZORIA_FILES_CHUNK"] = str(chunk)
        r = subprocess.run([str(FILES), "--run-ops", str(spec)], env=env, capture_output=True, text=True, timeout=60)
        assert r.returncode == 0, r.stderr
        return json.loads(r.stdout)

    def leftovers(self):
        return [p for p in self.tmp.rglob("*") if ".zoria-part-" in p.name or ".zoria-extract-" in p.name]


class Queue(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.box = Box(self._tmp.name)

    def test_copy_a_file_and_a_tree_whole_with_their_times(self):
        b = self.box
        (b.a / "one.txt").write_text("one")
        os.utime(b.a / "one.txt", (1_600_000_000, 1_600_000_000))
        tree = b.a / "tree/deep"
        tree.mkdir(parents=True)
        (tree / "leaf.bin").write_bytes(b"x" * 70_000)
        (b.a / "tree/link").symlink_to("deep/leaf.bin")
        (job,) = b.run({"kind": "copy", "sources": [str(b.a / "one.txt"), str(b.a / "tree")], "dest": str(b.b)}, chunk=4096)
        self.assertEqual(job["state"], "done", job)
        self.assertEqual((b.b / "one.txt").read_text(), "one")
        self.assertEqual(int((b.b / "one.txt").stat().st_mtime), 1_600_000_000)
        self.assertEqual((b.b / "tree/deep/leaf.bin").read_bytes(), b"x" * 70_000)
        self.assertEqual(os.readlink(b.b / "tree/link"), "deep/leaf.bin")           # a link stays a link, as it was
        self.assertEqual((job["done"], job["total"]), (70_003, 70_003))
        self.assertEqual(sorted(job["results"]), [str(b.b / "one.txt"), str(b.b / "tree")])
        self.assertTrue((b.a / "one.txt").exists())
        self.assertEqual(b.leftovers(), [])

    def test_nothing_is_written_over_unasked(self):
        b = self.box
        (b.a / "note.txt").write_text("new")
        (b.b / "note.txt").write_text("old")
        for policy in (None, "skip"):                           # no one to ask: it skips
            op = {"kind": "copy", "sources": [str(b.a / "note.txt")], "dest": str(b.b)}
            if policy:
                op["policy"] = policy
            (job,) = b.run(op)
            self.assertEqual((job["state"], job["skipped"], job["results"]), ("done", ["note.txt"], []), policy)
            self.assertEqual((b.b / "note.txt").read_text(), "old")
        (job,) = b.run({"kind": "move", "sources": [str(b.a / "note.txt")], "dest": str(b.b), "policy": "skip"})
        self.assertEqual(job["skipped"], ["note.txt"])
        self.assertEqual(((b.a / "note.txt").read_text(), (b.b / "note.txt").read_text()), ("new", "old"))   # a skipped move moves nothing

    def test_keep_both_numbers_the_new_one(self):
        b = self.box
        (b.a / "note.txt").write_text("new")
        (b.b / "note.txt").write_text("old")
        (b.a / "pack.tar.gz").write_text("new")
        (b.b / "pack.tar.gz").write_text("old")
        (job,) = b.run({"kind": "copy", "sources": [str(b.a / "note.txt"), str(b.a / "pack.tar.gz")], "dest": str(b.b), "policy": "keep-both"})
        self.assertEqual(job["state"], "done", job)
        self.assertEqual(((b.b / "note.txt").read_text(), (b.b / "note (2).txt").read_text()), ("old", "new"))
        self.assertEqual((b.b / "pack (2).tar.gz").read_text(), "new")               # the number before the whole suffix
        (job,) = b.run({"kind": "copy", "sources": [str(b.b / "note.txt")], "dest": str(b.b)})   # beside itself: a duplicate
        self.assertEqual(job["results"], [str(b.b / "note (3).txt")])

    def test_replace_sends_the_old_one_to_the_trash(self):
        b = self.box
        (b.a / "note.txt").write_text("new")
        (b.b / "note.txt").write_text("old")
        (job,) = b.run({"kind": "copy", "sources": [str(b.a / "note.txt")], "dest": str(b.b), "policy": "replace"})
        self.assertEqual(job["state"], "done", job)
        self.assertEqual((b.b / "note.txt").read_text(), "new")
        self.assertEqual((b.trash / "files/note.txt").read_text(), "old")            # still there to take back
        self.assertIn(f"Path={b.b}/note.txt", (b.trash / "info/note.txt.trashinfo").read_text())

    def test_move_and_a_folder_into_itself(self):
        b = self.box
        (b.a / "dir").mkdir()
        (b.a / "dir/f").write_text("f")
        (job,) = b.run({"kind": "move", "sources": [str(b.a / "dir")], "dest": str(b.b)})
        self.assertEqual(job["state"], "done", job)
        self.assertFalse((b.a / "dir").exists())
        self.assertEqual((b.b / "dir/f").read_text(), "f")
        (job,) = b.run({"kind": "copy", "sources": [str(b.b / "dir")], "dest": str(b.b / "dir")})
        self.assertEqual(job["state"], "failed", job)
        self.assertIn("inside itself", job["message"])
        self.assertEqual(sorted(p.name for p in (b.b / "dir").iterdir()), ["f"])

    def test_a_cancelled_copy_leaves_nothing_half_made(self):
        b = self.box
        (b.a / "big.bin").write_bytes(os.urandom(2_000_000))
        (b.a / "small.txt").write_text("s")
        (job,) = b.run({"kind": "copy", "sources": [str(b.a / "small.txt"), str(b.a / "big.bin")], "dest": str(b.b), "cancelAtBytes": 300_000},
                       chunk=16384)
        self.assertEqual(job["state"], "cancelled", job)
        self.assertLess(job["done"], 2_000_000)
        self.assertEqual(sorted(p.name for p in b.b.iterdir()), ["small.txt"])       # what was whole stays, the rest is gone
        self.assertEqual((b.a / "big.bin").stat().st_size, 2_000_000)
        self.assertEqual(b.leftovers(), [])
        # a cancelled move across the same rule: the original is still there
        (job,) = b.run({"kind": "move", "sources": [str(b.a / "big.bin")], "dest": str(b.b), "cancel": True})
        self.assertEqual(job["state"], "cancelled", job)
        self.assertTrue((b.a / "big.bin").exists())

    def test_jobs_run_one_after_another_and_a_waiting_one_can_be_cancelled(self):
        b = self.box
        (b.a / "big.bin").write_bytes(os.urandom(1_500_000))
        (b.a / "later.bin").write_bytes(os.urandom(1_500_000))
        first, second, third = b.run({"kind": "copy", "sources": [str(b.a / "big.bin")], "dest": str(b.b)},
                                     {"kind": "copy", "sources": [str(b.a / "later.bin")], "dest": str(b.b), "cancel": True},
                                     {"kind": "move", "sources": [str(b.b / "big.bin")], "dest": str(b.a), "policy": "keep-both"},
                                     chunk=8192)
        self.assertEqual((first["state"], second["state"], third["state"]), ("done", "cancelled", "done"))
        self.assertFalse((b.b / "later.bin").exists())
        self.assertEqual(third["results"], [str(b.a / "big (2).bin")])             # the third saw what the first had made
        self.assertEqual([j["id"] for j in (first, second, third)], [1, 2, 3])

    def test_trash_restore_and_delete(self):
        b = self.box
        (b.a / "doc.txt").write_text("doc")
        (job,) = b.run({"kind": "trash", "sources": [str(b.a / "doc.txt")]})
        self.assertEqual(job["state"], "done", job)
        self.assertFalse((b.a / "doc.txt").exists())
        info = b.trash / "info/doc.txt.trashinfo"
        self.assertIn(f"Path={b.a}/doc.txt", info.read_text())
        (b.a / "doc.txt").write_text("a newer one")              # its place taken since
        (job,) = b.run({"kind": "restore", "sources": [str(b.trash / "files/doc.txt")], "extra": [str(b.a / "doc.txt")]})
        self.assertEqual(job["results"], [str(b.a / "doc (2).txt")])
        self.assertEqual(((b.a / "doc.txt").read_text(), (b.a / "doc (2).txt").read_text()), ("a newer one", "doc"))
        self.assertFalse(info.exists())
        (b.a / "gone").mkdir()
        (b.a / "gone/x").write_text("x")
        (job,) = b.run({"kind": "trash", "sources": [str(b.a / "gone")]})
        (job,) = b.run({"kind": "delete", "sources": [str(b.trash / "files/gone")], "extra": [str(b.trash / "info/gone.trashinfo")]})
        self.assertEqual(job["state"], "done", job)
        self.assertEqual(list((b.trash / "files").iterdir()) + list((b.trash / "info").iterdir()), [])
        (job,) = b.run({"kind": "trash", "sources": [str(b.a / "never-was")]})
        self.assertEqual(job["state"], "failed")

    def test_an_archive_unpacks_into_a_place_of_its_own(self):
        b = self.box
        (b.a / "x.txt").write_text("from the archive")
        (b.a / "y.txt").write_text("y")
        with tarfile.open(b.b / "pack.tar.gz", "w:gz") as t:
            t.add(b.a / "x.txt", "x.txt")
            t.add(b.a / "y.txt", "y.txt")
        with zipfile.ZipFile(b.b / "single.zip", "w") as z:
            z.write(b.a / "x.txt", "x.txt")
        (b.b / "x.txt").write_text("mine")                       # the same names already here
        (b.b / "pack").mkdir()
        (b.b / "pack/x.txt").write_text("mine too")
        one, two = b.run({"kind": "extract", "sources": [str(b.b / "pack.tar.gz")], "dest": str(b.b)},
                         {"kind": "extract", "sources": [str(b.b / "single.zip")], "dest": str(b.b)})
        self.assertEqual((one["state"], two["state"]), ("done", "done"), (one, two))
        self.assertEqual(one["results"], [str(b.b / "pack (2)")])                     # several things: a folder after the archive
        self.assertEqual(sorted(p.name for p in (b.b / "pack (2)").iterdir()), ["x.txt", "y.txt"])
        self.assertEqual(two["results"], [str(b.b / "x (2).txt")])                    # one thing: the thing itself
        self.assertEqual(((b.b / "x.txt").read_text(), (b.b / "pack/x.txt").read_text()), ("mine", "mine too"))
        self.assertEqual((b.b / "x (2).txt").read_text(), "from the archive")
        (b.b / "broken.tar.gz").write_bytes(b"not an archive")
        (job,) = b.run({"kind": "extract", "sources": [str(b.b / "broken.tar.gz")], "dest": str(b.b)})
        self.assertEqual(job["state"], "failed")
        self.assertEqual(b.leftovers(), [])

    def test_compress_makes_a_new_archive_never_writing_over_one(self):
        b = self.box
        (b.a / "x.txt").write_text("x")
        (b.a / "d").mkdir()
        (b.a / "d/y.txt").write_text("y")
        (b.a / "out.tar.gz").write_text("already an archive here")
        op = {"kind": "compress", "sources": [str(b.a / "x.txt"), str(b.a / "d")], "dest": str(b.a / "out.tar.gz")}
        (job,) = b.run(op)
        self.assertEqual(job["state"], "done", job)
        self.assertEqual(job["results"], [str(b.a / "out (2).tar.gz")])
        self.assertEqual((b.a / "out.tar.gz").read_text(), "already an archive here")
        with tarfile.open(b.a / "out (2).tar.gz") as t:
            self.assertEqual(sorted(n.rstrip("/") for n in t.getnames()), ["d", "d/y.txt", "x.txt"])
        (job,) = b.run(dict(op, dest=str(b.a / "out.zip")))
        self.assertEqual(job["state"], "done", job)
        with zipfile.ZipFile(b.a / "out.zip") as z:
            self.assertIn("d/y.txt", z.namelist())
        self.assertEqual(b.leftovers(), [])

    def test_a_link_comes_down_beside_the_rest_never_over_a_file(self):
        """The queue's download (no shell for SIPHON, ROADMAP 10): curl into a hidden folder, then moved in under a free name."""
        import http.server
        import threading
        b = self.box
        served = b.tmp / "served"
        served.mkdir()
        (served / "pack.bin").write_bytes(b"z" * 300_000)
        quiet = type("Quiet", (http.server.SimpleHTTPRequestHandler,), {"log_message": lambda *a: None})
        httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), lambda *a, **k: quiet(*a, directory=str(served), **k))
        threading.Thread(target=httpd.serve_forever, daemon=True).start()
        self.addCleanup(httpd.shutdown)
        base = f"http://127.0.0.1:{httpd.server_address[1]}"
        (b.b / "pack.bin").write_text("mine")
        (job,) = b.run({"kind": "download", "sources": [base + "/pack.bin"], "dest": str(b.b)})
        self.assertEqual(job["state"], "done", job)
        self.assertEqual(job["results"], [str(b.b / "pack (2).bin")])
        self.assertEqual((b.b / "pack (2).bin").read_bytes(), b"z" * 300_000)
        self.assertEqual((b.b / "pack.bin").read_text(), "mine")
        (job,) = b.run({"kind": "download", "sources": [base + "/missing.bin"], "dest": str(b.b)})
        self.assertEqual(job["state"], "failed", job)
        (job,) = b.run({"kind": "download", "sources": ["file:///etc/passwd"], "dest": str(b.b)})
        self.assertEqual(job["state"], "failed", job)
        self.assertEqual(sorted(p.name for p in b.b.iterdir()), ["pack (2).bin", "pack.bin"])     # no .zoria-download-* left


class Window(unittest.TestCase):
    def test_the_window_lists_a_folder_and_shows_its_queue(self):
        with tempfile.TemporaryDirectory() as tmp:
            here = Path(tmp, "here")
            (here / "folder").mkdir(parents=True)
            (here / "Zebra").mkdir()
            (here / "file.txt").write_text("f")
            (here / "apple.txt").write_text("a")
            env = dict(os.environ, QT_QPA_PLATFORM="offscreen", ZORIA_FILES_DRIVES="", HOME=tmp, XDG_DATA_HOME=tmp + "/data", XDG_CONFIG_HOME=tmp + "/config",
                       XDG_STATE_HOME=tmp + "/state", XDG_CACHE_HOME=tmp + "/cache")
            r = subprocess.run([str(FILES), str(here), "--dump-json"], env=env, capture_output=True, text=True, timeout=30)
            self.assertEqual(r.returncode, 0, r.stderr)
            state = json.loads(r.stdout)
            self.assertEqual([(e["name"], e["isDir"]) for e in state["entries"]], [("folder", True), ("Zebra", True), ("apple.txt", False), ("file.txt", False)])           # folders first
            self.assertEqual(state["queue"], [])
            self.assertEqual((state["queuePanel"]["shown"], state["queuePanel"]["rows"]), (False, 0))
            # files handed to the window become jobs in its panel; with no one to answer, the taken name is skipped
            other = Path(tmp, "other")
            other.mkdir()
            (other / "new.txt").write_text("new")
            (other / "file.txt").write_text("theirs")
            r = subprocess.run([str(FILES), str(here), "--copy-here", str(other / "new.txt"), str(other / "file.txt"), "--dump-json"],
                               env=env, capture_output=True, text=True, timeout=30)
            self.assertEqual(r.returncode, 0, r.stderr)
            state = json.loads(r.stdout)
            (job,) = state["queue"]
            self.assertEqual((job["state"], job["skipped"], job["results"]), ("done", ["file.txt"], [str(here / "new.txt")]))
            self.assertEqual((here / "file.txt").read_text(), "f")
            self.assertEqual({k: state["queuePanel"][k] for k in ("shown", "rows", "head")}, {"shown": True, "rows": 1, "head": "Queue  ·  nothing left to do"})
            self.assertIn("new.txt", [e["name"] for e in state["entries"]])       # the list shows what the job made

    def test_the_path_is_a_row_of_crumbs(self):
        with tempfile.TemporaryDirectory() as tmp:
            deep = Path(tmp, "Projects/shell/tools/apps/deep/deeper")
            deep.mkdir(parents=True)
            env = dict(os.environ, QT_QPA_PLATFORM="offscreen", ZORIA_FILES_DRIVES="", HOME=tmp, XDG_DATA_HOME=tmp + "/data", XDG_CONFIG_HOME=tmp + "/config",
                       XDG_STATE_HOME=tmp + "/state", XDG_CACHE_HOME=tmp + "/cache")

            def crumbs(target):
                r = subprocess.run([str(FILES), str(target), "--dump-json"], env=env, capture_output=True, text=True, timeout=30)
                self.assertEqual(r.returncode, 0, r.stderr)
                return [(c["label"], c["path"]) for c in json.loads(r.stdout)["crumbs"]]

            home = str(Path(tmp).resolve())
            self.assertEqual(crumbs(tmp), [("Home", home)])
            got = crumbs(deep)
            self.assertEqual([c[0] for c in got], ["Home", "Projects", "shell", "tools", "apps", "deep", "deeper"])
            self.assertEqual(got[2][1], home + "/Projects/shell")           # each crumb leads to its own folder
            self.assertEqual(got[-1][1], str(deep.resolve()))
            self.assertEqual(crumbs("/usr/share")[:3], [("/", "/"), ("usr", "/usr"), ("share", "/usr/share")])   # outside home: from the root
            self.assertEqual(crumbs("trash:///"), [("Trash", "trash:///")])

    def test_it_is_called_index_and_every_operation_is_queued(self):
        source = (ROOT / "vendor/index/src/index.cpp").read_text()
        entry = (ROOT / "integrations/applications/zoria-files.desktop").read_text()
        for text in (source, entry, (ROOT / "vendor/index/src/files_queue.hpp").read_text()):
            self.assertNotIn("FOLIO", text)
        self.assertIn("StartupWMClass=zoria-files", entry)
        self.assertIn("Name=INDEX\n", entry)                    # the user's name; the program stays zoria-files
        self.assertIn("Inventory, Navigation, Deletion, EXtraction", entry)
        self.assertIn('setWindowTitle("INDEX")', source)
        self.assertIn('setApplicationName(INDEX_APP)', source)
        self.assertIn('#define INDEX_APP "zoria-files"', source)  # ZORIA's build (INDEX_ZORIA); on its own it is index
        body = source[source.index("class FileManagerWindow"):source.index("} // namespace")]   # the window itself, not main()'s test switches
        for direct in ("QFile::copy(", "removeRecursively(", "QFile::remove(", "QFile::rename(e.path"):
            self.assertNotIn(direct, body, direct)               # the window itself copies and deletes nothing
        for kind in ("Copy", "Move", "Trash", "Delete", "Restore", "Extract", "Compress"):
            self.assertIn(f"fq::Kind::{kind}", body)


if __name__ == "__main__":
    unittest.main()
