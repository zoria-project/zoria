"""The file manager where mistakes cost the most (ROADMAP 40): losing, overwriting or half-writing someone's files.
Every test runs the real queue (zoria-files --run-ops) or the real window offscreen, in temporary directories with a
home and a Trash of their own. What is checked each time is what is on the disk afterwards, not only what the job says."""
import hashlib
import io
import json
import os
import random
import stat
import subprocess
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_files_queue import FILES, ROOT, Box  # noqa: E402

SHM = Path("/dev/shm")


def setUpModule():
    if not os.environ.get("INDEX_BUILT"):                           # built already by whoever runs several suites
        subprocess.run(["sh", str(ROOT / "build.sh")], check=True, stdout=subprocess.DEVNULL)


def picture(root):
    """Everything under a folder: path -> what it is (a link's target, a folder's mode, a file's mode and hash)."""
    out = {}
    root = Path(root)
    for p in sorted(root.rglob("*")):
        rel = str(p.relative_to(root))
        st = p.lstat()
        if p.is_symlink():
            out[rel] = ("link", os.readlink(p))
        elif p.is_dir():
            out[rel] = ("dir", stat.S_IMODE(st.st_mode))
        else:
            out[rel] = ("file", stat.S_IMODE(st.st_mode), hashlib.sha256(p.read_bytes()).hexdigest())
    return out


def random_tree(root, rnd, depth=3):
    """A folder of awkward things: nested folders, empty ones, odd names, links (one dangling), modes."""
    names = ["plain.txt", "spaces in name.md", "żółć ąę.txt", "日本語.dat", "-dash-first", ".hidden", "no_ext", "a (2).txt",
             "tab\there", "quote'\"s", "trailing.dot.", "UPPER.TXT", "new\nline", "x" * 120 + ".bin"]
    root.mkdir(parents=True, exist_ok=True)
    for name in rnd.sample(names, rnd.randint(3, 7)):
        f = root / name
        f.write_bytes(rnd.randbytes(rnd.choice([0, 1, 17, 4096, 4097, 70_000])))
        f.chmod(rnd.choice([0o644, 0o600, 0o755, 0o444]))
    (root / "empty-folder").mkdir(exist_ok=True)
    (root / "link-to-file").symlink_to(next(p.name for p in root.iterdir() if p.is_file()))
    (root / "dangling").symlink_to("nowhere/at/all")
    (root / "link-up").symlink_to("..")
    if depth:
        for n in range(rnd.randint(1, 2)):
            random_tree(root / f"sub {n}", rnd, depth - 1)


class Base(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.box = Box(self._tmp.name)

    def other_filesystem(self):
        """A folder on another filesystem than the box, or the test is skipped."""
        if not SHM.is_dir() or SHM.stat().st_dev == self.box.tmp.stat().st_dev or not os.access(SHM, os.W_OK):
            self.skipTest("no second filesystem to write on here")
        d = tempfile.TemporaryDirectory(dir=SHM)
        self.addCleanup(d.cleanup)
        return Path(d.name)


class WholeTrees(Base):
    def test_a_copied_tree_is_the_same_tree_and_the_original_is_untouched(self):
        b = self.box
        for seed in (1, 2, 3):
            src = b.a / f"tree{seed}"
            random_tree(src, random.Random(seed))
            before = picture(src)
            (job,) = b.run({"kind": "copy", "sources": [str(src)], "dest": str(b.b)}, chunk=4096)
            self.assertEqual(job["state"], "done", job)
            self.assertEqual(picture(b.b / src.name), before, seed)
            self.assertEqual(picture(src), before, seed)
            self.assertEqual(job["done"], job["total"])
        self.assertEqual(b.leftovers(), [])

    def test_a_moved_tree_arrives_whole_and_comes_back_whole(self):
        b = self.box
        src = b.a / "tree"
        random_tree(src, random.Random(11))
        before = picture(src)
        (job,) = b.run({"kind": "move", "sources": [str(src)], "dest": str(b.b)})
        self.assertEqual(job["state"], "done", job)
        self.assertFalse(src.exists())
        self.assertEqual(picture(b.b / "tree"), before)
        (job,) = b.run({"kind": "move", "sources": [str(b.b / "tree")], "dest": str(b.a)})
        self.assertEqual(picture(src), before)

    def test_across_filesystems_a_move_is_a_whole_copy_then_the_original_goes(self):
        b = self.box
        far = self.other_filesystem()
        src = b.a / "tree"
        random_tree(src, random.Random(21))
        before = picture(src)
        (job,) = b.run({"kind": "move", "sources": [str(src)], "dest": str(far)}, chunk=4096)
        self.assertEqual(job["state"], "done", job)
        self.assertFalse(src.exists())
        self.assertEqual(picture(far / "tree"), before)
        self.assertEqual([p for p in far.iterdir() if ".zoria-part-" in p.name], [])

    def test_a_move_across_filesystems_cancelled_halfway_loses_nothing(self):
        b = self.box
        far = self.other_filesystem()
        src = b.a / "tree"
        src.mkdir()
        for n in range(6):
            (src / f"f{n}.bin").write_bytes(os.urandom(200_000))
        before = picture(src)
        (job,) = b.run({"kind": "move", "sources": [str(src)], "dest": str(far), "cancelAtBytes": 500_000}, chunk=8192)
        self.assertEqual(job["state"], "cancelled", job)
        self.assertEqual(picture(src), before)                    # every original still there, whole
        self.assertEqual(list(far.iterdir()), [])                 # and nothing half-made on the other side

    def test_trash_on_another_filesystem_and_back(self):
        b = self.box
        far = self.other_filesystem()
        (far / "doc.txt").write_text("far away")
        (job,) = b.run({"kind": "trash", "sources": [str(far / "doc.txt")]})
        self.assertEqual(job["state"], "done", job)
        self.assertFalse((far / "doc.txt").exists())
        self.assertEqual((b.trash / "files/doc.txt").read_text(), "far away")
        (job,) = b.run({"kind": "restore", "sources": [str(b.trash / "files/doc.txt")], "extra": [str(far / "doc.txt")]})
        self.assertEqual(job["state"], "done", job)
        self.assertEqual((far / "doc.txt").read_text(), "far away")
        self.assertEqual(list((b.trash / "files").iterdir()), [])


class NeverOverwrite(Base):
    def conflict(self, kind="file"):
        b = self.box
        if kind == "file":
            (b.a / "thing").write_text("new")
            (b.b / "thing").write_text("old")
        else:
            (b.a / "thing").mkdir()
            (b.a / "thing/new.txt").write_text("new")
            (b.b / "thing").mkdir()
            (b.b / "thing/old.txt").write_text("old")
        return picture(b.b)

    def test_skip_leaves_both_sides_exactly_as_they_were(self):
        for kind in ("file", "folder"):
            for op in ("copy", "move"):
                with self.subTest(kind=kind, op=op):
                    self.setUp()
                    b = self.box
                    there = self.conflict(kind)
                    here = picture(b.a)
                    (job,) = b.run({"kind": op, "sources": [str(b.a / "thing")], "dest": str(b.b), "policy": "skip"})
                    self.assertEqual((job["state"], job["skipped"], job["results"]), ("done", ["thing"], []))
                    self.assertEqual((picture(b.b), picture(b.a)), (there, here))

    def test_a_folder_is_never_merged_into_one_of_the_same_name(self):
        b = self.box
        self.conflict("folder")
        (job,) = b.run({"kind": "copy", "sources": [str(b.a / "thing")], "dest": str(b.b), "policy": "keep-both"})
        self.assertEqual(job["results"], [str(b.b / "thing (2)")])
        self.assertEqual(sorted(p.name for p in (b.b / "thing").iterdir()), ["old.txt"])
        self.assertEqual(sorted(p.name for p in (b.b / "thing (2)").iterdir()), ["new.txt"])

    def test_replace_keeps_the_old_one_in_the_trash_whatever_it_was(self):
        for kind in ("file", "folder"):
            for op in ("copy", "move"):
                with self.subTest(kind=kind, op=op):
                    self.setUp()
                    b = self.box
                    self.conflict(kind)
                    (job,) = b.run({"kind": op, "sources": [str(b.a / "thing")], "dest": str(b.b), "policy": "replace"})
                    self.assertEqual(job["state"], "done", job)
                    old = b.trash / "files/thing"
                    if kind == "file":
                        self.assertEqual(((b.b / "thing").read_text(), old.read_text()), ("new", "old"))
                    else:
                        self.assertEqual(sorted(p.name for p in (b.b / "thing").iterdir()), ["new.txt"])
                        self.assertEqual(sorted(p.name for p in old.iterdir()), ["old.txt"])
                    self.assertEqual((b.a / "thing").exists(), op == "copy")
                    self.assertEqual(b.leftovers(), [])

    def test_a_replace_that_is_cancelled_or_fails_has_replaced_nothing(self):
        b = self.box
        (b.a / "big.bin").write_bytes(os.urandom(1_000_000))
        (b.b / "big.bin").write_text("the old one")
        (job,) = b.run({"kind": "copy", "sources": [str(b.a / "big.bin")], "dest": str(b.b), "policy": "replace", "cancelAtBytes": 200_000},
                       chunk=8192)
        self.assertEqual(job["state"], "cancelled", job)
        self.assertEqual((b.b / "big.bin").read_text(), "the old one")              # still in its place, not in the Trash
        self.assertFalse((b.trash / "files/big.bin").exists())
        (b.a / "locked.bin").write_text("cannot be read")
        (b.a / "locked.bin").chmod(0)
        (b.b / "locked.bin").write_text("the old one")
        (job,) = b.run({"kind": "copy", "sources": [str(b.a / "locked.bin")], "dest": str(b.b), "policy": "replace"})
        if os.geteuid() != 0:
            self.assertEqual(job["state"], "failed", job)
            self.assertEqual((b.b / "locked.bin").read_text(), "the old one")
        self.assertEqual(b.leftovers(), [])

    def test_numbered_names_never_land_on_a_taken_one(self):
        b = self.box
        for name in ("note.txt", "note (2).txt", "note (3).txt", ".profile", "Makefile", "pack.tar.gz", "pack (2).tar.gz"):
            (b.b / name).write_text("old " + name)
        before = picture(b.b)
        for name, want in (("note.txt", "note (4).txt"), (".profile", ".profile (2)"), ("Makefile", "Makefile (2)"), ("pack.tar.gz", "pack (3).tar.gz")):
            (b.a / name).write_text("new")
            (job,) = b.run({"kind": "copy", "sources": [str(b.a / name)], "dest": str(b.b), "policy": "keep-both"})
            self.assertEqual(job["results"], [str(b.b / want)], name)
        after = picture(b.b)
        for rel, what in before.items():
            self.assertEqual(after[rel], what, rel)                 # every old one unchanged

    def test_a_dangling_link_in_the_way_still_counts_as_taken(self):
        b = self.box
        (b.a / "name").write_text("new")
        (b.b / "name").symlink_to("nowhere")
        (job,) = b.run({"kind": "copy", "sources": [str(b.a / "name")], "dest": str(b.b), "policy": "skip"})
        self.assertEqual(job["skipped"], ["name"])
        self.assertEqual(os.readlink(b.b / "name"), "nowhere")

    def test_an_earlier_half_made_file_of_someone_else_is_not_removed(self):
        b = self.box
        (b.a / "f.txt").write_text("new")
        mine = b.b / ".f.txt.zoria-part-1"                        # the very name the first job would use
        mine.write_text("someone's own file")
        (job,) = b.run({"kind": "copy", "sources": [str(b.a / "f.txt")], "dest": str(b.b)})
        self.assertEqual(job["state"], "done", job)
        self.assertEqual((mine.read_text(), (b.b / "f.txt").read_text()), ("someone's own file", "new"))

    def test_copy_and_move_of_a_file_onto_itself(self):
        b = self.box
        (b.a / "f.txt").write_text("only one")
        (job,) = b.run({"kind": "move", "sources": [str(b.a / "f.txt")], "dest": str(b.a), "policy": "replace"})
        self.assertEqual((job["state"], job["results"]), ("done", []))
        self.assertEqual((b.a / "f.txt").read_text(), "only one")
        self.assertFalse((b.trash / "files").exists() and list((b.trash / "files").iterdir()))
        (b.tmp / "alias").symlink_to(b.a)                          # the same folder under another name
        (job,) = b.run({"kind": "move", "sources": [str(b.a / "f.txt")], "dest": str(b.tmp / "alias"), "policy": "replace"})
        self.assertEqual((b.a / "f.txt").read_text(), "only one")
        self.assertEqual(sorted(p.name for p in b.a.iterdir()), ["f.txt"])


class Links(Base):
    def test_deleting_or_trashing_a_link_never_touches_what_it_points_at(self):
        b = self.box
        (b.b / "precious").mkdir()
        (b.b / "precious/data.txt").write_text("keep me")
        for n, kind in enumerate(("delete", "trash")):
            link = b.a / f"link{n}"
            link.symlink_to(b.b / "precious")
            (job,) = b.run({"kind": kind, "sources": [str(link)]})
            self.assertEqual(job["state"], "done", job)
            self.assertFalse(link.is_symlink())
            self.assertEqual((b.b / "precious/data.txt").read_text(), "keep me", kind)

    def test_deleting_a_folder_does_not_follow_links_out_of_it(self):
        b = self.box
        (b.b / "outside.txt").write_text("outside")
        (b.b / "outdir").mkdir()
        (b.b / "outdir/x").write_text("x")
        d = b.a / "doomed"
        d.mkdir()
        (d / "to-file").symlink_to(b.b / "outside.txt")
        (d / "to-dir").symlink_to(b.b / "outdir")
        (d / "inner").mkdir()
        (d / "inner/up").symlink_to("../..")
        (job,) = b.run({"kind": "delete", "sources": [str(d)]})
        self.assertEqual(job["state"], "done", job)
        self.assertFalse(d.exists())
        self.assertEqual(((b.b / "outside.txt").read_text(), (b.b / "outdir/x").read_text()), ("outside", "x"))
        self.assertTrue(b.a.is_dir())

    def test_a_copy_does_not_walk_through_links_or_loop(self):
        b = self.box
        d = b.a / "loop"
        d.mkdir()
        (d / "self").symlink_to(".")
        (d / "parent").symlink_to("..")
        (d / "f").write_text("f")
        (job,) = b.run({"kind": "copy", "sources": [str(d)], "dest": str(b.b)})
        self.assertEqual(job["state"], "done", job)
        self.assertEqual(picture(b.b / "loop"), picture(d))
        self.assertEqual(job["total"], 1)

    def test_a_folder_cannot_go_inside_itself_even_through_a_link(self):
        b = self.box
        d = b.a / "dir"
        (d / "sub").mkdir(parents=True)
        (b.b / "way-in").symlink_to(d / "sub")
        for op in ("copy", "move"):
            (job,) = b.run({"kind": op, "sources": [str(d)], "dest": str(b.b / "way-in")})
            self.assertEqual(job["state"], "failed", job)
            self.assertEqual(sorted(p.name for p in d.iterdir()), ["sub"])
            self.assertEqual(list((d / "sub").iterdir()), [])


class Trouble(Base):
    def test_what_cannot_be_read_fails_alone_and_leaves_no_part(self):
        if os.geteuid() == 0:
            self.skipTest("root reads everything")
        b = self.box
        for name in ("a.txt", "locked.txt", "z.txt"):
            (b.a / name).write_text(name)
        (b.a / "locked.txt").chmod(0)
        (job,) = b.run({"kind": "copy", "sources": [str(b.a / n) for n in ("a.txt", "locked.txt", "z.txt")], "dest": str(b.b)})
        self.assertEqual(job["state"], "failed", job)
        self.assertIn("locked.txt", job["message"])
        self.assertEqual(sorted(p.name for p in b.b.iterdir()), ["a.txt", "z.txt"])   # the others went through
        self.assertEqual(b.leftovers(), [])

    def test_a_tree_with_one_unreadable_file_is_not_left_half_copied_or_half_moved(self):
        if os.geteuid() == 0:
            self.skipTest("root reads everything")
        b = self.box
        d = b.a / "tree"
        d.mkdir()
        for name in ("1.txt", "2.txt", "3.txt"):
            (d / name).write_text(name)
        (d / "2.txt").chmod(0)
        far = self.other_filesystem()
        for op, dest in (("copy", b.b), ("move", far)):
            (job,) = b.run({"kind": op, "sources": [str(d)], "dest": str(dest)})
            self.assertEqual(job["state"], "failed", (op, job))
            self.assertEqual(list(dest.iterdir()), [], op)         # all of it or none of it
            self.assertEqual(sorted(p.name for p in d.iterdir()), ["1.txt", "2.txt", "3.txt"], op)

    def test_a_folder_that_cannot_be_written_in(self):
        if os.geteuid() == 0:
            self.skipTest("root writes everywhere")
        b = self.box
        (b.a / "f.txt").write_text("f")
        b.b.chmod(0o555)
        self.addCleanup(b.b.chmod, 0o755)
        for op in ("copy", "move"):
            (job,) = b.run({"kind": op, "sources": [str(b.a / "f.txt")], "dest": str(b.b)})
            self.assertEqual(job["state"], "failed", job)
            self.assertEqual((b.a / "f.txt").read_text(), "f")
        (job,) = b.run({"kind": "extract", "sources": [str(b.a / "f.txt")], "dest": str(b.b)})
        self.assertEqual(job["state"], "failed", job)

    def test_what_cannot_be_deleted_is_said_not_swallowed(self):
        if os.geteuid() == 0:
            self.skipTest("root deletes everything")
        b = self.box
        d = b.a / "kept"
        d.mkdir()
        (d / "x").write_text("x")
        d.chmod(0o555)
        self.addCleanup(d.chmod, 0o755)
        (job,) = b.run({"kind": "delete", "sources": [str(d)]})
        self.assertEqual(job["state"], "failed", job)
        self.assertEqual((job["results"], (d / "x").read_text()), ([], "x"))

    def test_destinations_and_sources_that_are_not_there(self):
        b = self.box
        (b.a / "f.txt").write_text("f")
        (b.b / "a-file").write_text("not a folder")
        for dest in (b.b / "missing", b.b / "a-file"):
            for op in ("copy", "move"):
                (job,) = b.run({"kind": op, "sources": [str(b.a / "f.txt")], "dest": str(dest)})
                self.assertEqual(job["state"], "failed", job)
        self.assertEqual(((b.a / "f.txt").read_text(), (b.b / "a-file").read_text()), ("f", "not a folder"))
        for op in ("copy", "move", "trash"):
            (job,) = b.run({"kind": op, "sources": [str(b.a / "ghost"), str(b.a / "f.txt")], "dest": str(b.b), "policy": "keep-both"})
            self.assertEqual(job["state"], "failed", job)           # the ghost is reported …
            self.assertEqual(len(job["results"]), 1, job)            # … and the real one still done
            (b.a / "f.txt").write_text("f")

    def test_pipes_and_sockets_are_left_out_not_waited_on(self):
        b = self.box
        d = b.a / "odd"
        d.mkdir()
        os.mkfifo(d / "pipe")
        (d / "f").write_text("f")
        (job,) = b.run({"kind": "copy", "sources": [str(d)], "dest": str(b.b)})    # would hang forever if it opened the pipe
        self.assertEqual(job["state"], "done", job)
        self.assertEqual(sorted(p.name for p in (b.b / "odd").iterdir()), ["f"])
        self.assertTrue(any("pipe" in s for s in job["skipped"]))
        (job,) = b.run({"kind": "delete", "sources": [str(d)]})
        self.assertFalse(d.exists())

    def test_a_later_job_sees_what_an_earlier_one_did(self):
        b = self.box
        (b.a / "f.txt").write_text("f")
        jobs = b.run({"kind": "move", "sources": [str(b.a / "f.txt")], "dest": str(b.b)},
                     {"kind": "move", "sources": [str(b.a / "f.txt")], "dest": str(b.b)},          # already gone
                     {"kind": "copy", "sources": [str(b.b / "f.txt")], "dest": str(b.a)},
                     {"kind": "trash", "sources": [str(b.b / "f.txt")]},
                     {"kind": "delete", "sources": [str(b.trash / "files/f.txt")], "extra": [str(b.trash / "info/f.txt.trashinfo")]})
        self.assertEqual([j["state"] for j in jobs], ["done", "failed", "done", "done", "done"])
        self.assertEqual(sorted(p.name for p in b.a.iterdir()), ["f.txt"])
        self.assertEqual(list(b.b.iterdir()), [])

    def test_bad_requests_do_nothing(self):
        b = self.box
        (b.a / "f.txt").write_text("f")
        spec = b.tmp / "bad.json"
        env = dict(os.environ, HOME=str(b.tmp), XDG_DATA_HOME=str(b.data), ZORIA_FILES_DRIVES="")
        for text in ("not json", json.dumps({"ops": [{"kind": "shred", "sources": [str(b.a / "f.txt")]}]})):
            spec.write_text(text)
            r = subprocess.run([str(FILES), "--run-ops", str(spec)], env=env, capture_output=True, text=True, timeout=30)
            self.assertIn(r.stdout.strip(), ("", "[]"))
            self.assertEqual((b.a / "f.txt").read_text(), "f")
        r = subprocess.run([str(FILES), "--run-ops", str(b.tmp / "no-such-file")], env=env, capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 2)


class Guarded(Base):
    def test_home_the_root_and_what_home_is_inside_cannot_be_removed(self):
        b = self.box                                               # HOME is the box itself here
        (b.a / "f.txt").write_text("f")
        before = picture(b.a)
        for kind in ("delete", "trash", "move"):
            for victim in (str(b.tmp), str(b.tmp) + "/", str(b.tmp.parent), "/", str(b.a / ".." ), ""):
                (job,) = b.run({"kind": kind, "sources": [victim], "dest": str(b.b)})
                self.assertEqual((job["state"], job["results"]), ("failed", []), (kind, victim))
                self.assertEqual(picture(b.a), before, (kind, victim))
        self.assertFalse((b.trash / "files").exists() and list((b.trash / "files").iterdir()))
        (job,) = b.run({"kind": "delete", "sources": [str(b.a)]})  # a folder inside home is yours to delete
        self.assertEqual(job["state"], "done", job)


class TrashRules(Base):
    def test_same_names_in_the_trash_stay_apart_and_each_goes_home(self):
        b = self.box
        homes = []
        for n, folder in enumerate((b.a, b.b, b.a / "deep")):
            folder.mkdir(exist_ok=True)
            (folder / "same.txt").write_text(f"number {n}")
            homes.append(folder / "same.txt")
            (job,) = b.run({"kind": "trash", "sources": [str(folder / "same.txt")]})
            self.assertEqual(job["state"], "done", job)
        kept = sorted(p.name for p in (b.trash / "files").iterdir())
        self.assertEqual(kept, ["same.2.txt", "same.3.txt", "same.txt"])
        self.assertEqual(sorted(p.name for p in (b.trash / "info").iterdir()), [k + ".trashinfo" for k in kept])
        # restore each the way the window does: where its record says
        for name in kept:
            record = (b.trash / "info" / (name + ".trashinfo")).read_text()
            from urllib.parse import unquote
            home = unquote(next(line[5:] for line in record.splitlines() if line.startswith("Path=")))
            (job,) = b.run({"kind": "restore", "sources": [str(b.trash / "files" / name)], "extra": [home]})
            self.assertEqual(job["results"], [home], name)
        self.assertEqual([h.read_text() for h in homes], ["number 0", "number 1", "number 2"])
        self.assertEqual(list((b.trash / "files").iterdir()) + list((b.trash / "info").iterdir()), [])

    def test_the_record_holds_awkward_names_the_standard_way(self):
        b = self.box
        name = "żółw 100% & co #1?.txt"
        (b.a / name).write_text("x")
        (job,) = b.run({"kind": "trash", "sources": [str(b.a / name)]})
        record = (b.trash / "info" / (name + ".trashinfo")).read_text()
        self.assertTrue(record.startswith("[Trash Info]\nPath="))
        line = record.splitlines()[1]
        self.assertNotIn(" ", line)
        self.assertNotIn("%2F", line)                              # slashes stay slashes
        from urllib.parse import unquote
        self.assertEqual(unquote(line[5:]), str(b.a / name))
        self.assertRegex(record.splitlines()[2], r"^DeletionDate=\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d$")

    def test_restore_rebuilds_a_missing_folder_and_never_lands_on_a_newer_file(self):
        b = self.box
        d = b.a / "was/here"
        d.mkdir(parents=True)
        (d / "doc.txt").write_text("old doc")
        b.run({"kind": "trash", "sources": [str(d / "doc.txt")]})
        b.run({"kind": "delete", "sources": [str(b.a / "was")]})
        (job,) = b.run({"kind": "restore", "sources": [str(b.trash / "files/doc.txt")], "extra": [str(d / "doc.txt")]})
        self.assertEqual((d / "doc.txt").read_text(), "old doc")
        (job,) = b.run({"kind": "restore", "sources": [str(b.trash / "files/nothing")], "extra": [""]})
        self.assertEqual(job["state"], "failed")

    def test_a_cancelled_delete_stops_and_says_how_far_it_got(self):
        b = self.box
        d = b.a / "many"
        d.mkdir()
        for n in range(300):
            (d / f"{n:03}").write_text("x")
        (job,) = b.run({"kind": "delete", "sources": [str(d)], "cancel": True})
        self.assertEqual(job["state"], "cancelled", job)
        self.assertEqual(len(list(d.iterdir())), 300)               # cancelled before it started: nothing gone


class Archives(Base):
    def tar(self, path, members):
        with tarfile.open(path, "w:gz") as t:
            for name, data in members:
                info = tarfile.TarInfo(name)
                if data is None:
                    info.type = tarfile.SYMTYPE
                    info.linkname = "/etc/passwd"
                    t.addfile(info)
                else:
                    info.size = len(data)
                    t.addfile(info, io.BytesIO(data))

    def test_an_archive_cannot_write_outside_its_own_folder(self):
        b = self.box
        (b.tmp / "victim.txt").write_text("mine")
        (b.b / "victim.txt").write_text("mine too")
        self.tar(b.b / "evil.tar.gz", [("../victim.txt", b"overwritten"), ("../../victim.txt", b"overwritten"),
                                       (str(b.tmp / "victim.txt"), b"overwritten"), ("victim.txt", b"from archive"), ("ok/fine.txt", b"fine")])
        with zipfile.ZipFile(b.b / "evil.zip", "w") as z:
            z.writestr("../victim.txt", "overwritten")
            z.writestr("fine.txt", "fine")
            z.writestr("also.txt", "also")
        before = (b.tmp / "victim.txt").read_text(), (b.b / "victim.txt").read_text()
        jobs = b.run({"kind": "extract", "sources": [str(b.b / "evil.tar.gz")], "dest": str(b.b)},
                     {"kind": "extract", "sources": [str(b.b / "evil.zip")], "dest": str(b.b)})
        self.assertEqual(((b.tmp / "victim.txt").read_text(), (b.b / "victim.txt").read_text()), before)
        for p in b.tmp.rglob("*"):
            if p.is_file() and not p.is_symlink() and p.suffix not in (".gz", ".zip", ".json"):
                self.assertNotEqual(p.read_bytes(), b"overwritten", p) if not str(p).startswith(str(b.b / "evil")) else None
        self.assertEqual(b.leftovers(), [])
        for j in jobs:
            self.assertIn(j["state"], ("done", "failed"))
            for made in j["results"]:
                self.assertTrue(made.startswith(str(b.b) + "/evil"), made)   # whatever came out is inside a folder named after it

    def test_a_link_in_an_archive_is_not_followed_out(self):
        b = self.box
        self.tar(b.b / "sneaky.tar.gz", [("link", None), ("link/x", b"through the link"), ("plain.txt", b"plain")])
        (job,) = b.run({"kind": "extract", "sources": [str(b.b / "sneaky.tar.gz")], "dest": str(b.b)})
        self.assertIn(job["state"], ("done", "failed"))
        self.assertNotEqual(Path("/etc/passwd").read_bytes(), b"through the link")
        self.assertEqual(b.leftovers(), [])

    def test_unpacking_twice_and_next_to_the_same_names(self):
        b = self.box
        self.tar(b.b / "set.tar.gz", [("set/a.txt", b"a"), ("set/b.txt", b"b")])
        for want in ("set", "set (2)", "set (3)"):
            (job,) = b.run({"kind": "extract", "sources": [str(b.b / "set.tar.gz")], "dest": str(b.b)})
            self.assertEqual(job["results"], [str(b.b / want)])
        self.assertEqual(sorted(p.name for p in (b.b / "set").iterdir()), ["a.txt", "b.txt"])
        (b.b / "set/a.txt").write_text("edited since")
        b.run({"kind": "extract", "sources": [str(b.b / "set.tar.gz")], "dest": str(b.b)})
        self.assertEqual((b.b / "set/a.txt").read_text(), "edited since")

    def test_archives_with_awkward_names_inside_and_out(self):
        b = self.box
        src = b.a / "-rf name with spaces"
        src.mkdir()
        (src / "żółć.txt").write_text("ż")
        (b.a / "--help").write_text("not an option")
        for out in ("out put.tar.gz", "out.zip", "out.tar.xz"):
            (job,) = b.run({"kind": "compress", "sources": [str(src), str(b.a / "--help")], "dest": str(b.a / out)})
            self.assertEqual(job["state"], "done", (out, job))
            (job,) = b.run({"kind": "extract", "sources": [str(b.a / out)], "dest": str(b.b)})
            self.assertEqual(job["state"], "done", (out, job))
            made = Path(job["results"][0])
            self.assertEqual((made / "-rf name with spaces/żółć.txt").read_text(), "ż", out)
            self.assertEqual((made / "--help").read_text(), "not an option", out)
        self.assertEqual(sorted(p.name for p in b.a.iterdir()), ["--help", "-rf name with spaces", "out put.tar.gz", "out.tar.xz", "out.zip"])
        self.assertEqual(b.leftovers(), [])

    def test_a_broken_or_missing_archive_leaves_nothing_behind(self):
        b = self.box
        (b.b / "broken.zip").write_bytes(b"PK\x03\x04 not really")
        (b.b / "cut.tar.gz").write_bytes(b"\x1f\x8b\x08\x00" + os.urandom(200))
        before = picture(b.b)
        jobs = b.run({"kind": "extract", "sources": [str(b.b / "broken.zip")], "dest": str(b.b)},
                     {"kind": "extract", "sources": [str(b.b / "cut.tar.gz")], "dest": str(b.b)},
                     {"kind": "extract", "sources": [str(b.b / "none.zip")], "dest": str(b.b)},
                     {"kind": "compress", "sources": [str(b.b / "ghost")], "dest": str(b.b / "new.tar.gz")})
        self.assertEqual([j["state"] for j in jobs], ["failed"] * 4)
        self.assertEqual(picture(b.b), before)


class WindowChecks(unittest.TestCase):
    def dump(self, tmp, *args):
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", ZORIA_FILES_DRIVES="", HOME=tmp, XDG_DATA_HOME=tmp + "/data", XDG_CONFIG_HOME=tmp + "/config",
                   XDG_STATE_HOME=tmp + "/state", XDG_CACHE_HOME=tmp + "/cache")
        r = subprocess.run([str(FILES), *args, "--dump-json"], env=env, capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        return json.loads(r.stdout)

    def test_hidden_files_stay_hidden_and_a_missing_folder_falls_back_home(self):
        with tempfile.TemporaryDirectory() as tmp:
            here = Path(tmp, "here")
            here.mkdir()
            (here / ".secret").write_text("s")
            (here / "seen.txt").write_text("v")
            self.assertEqual([e["name"] for e in self.dump(tmp, str(here))["entries"]], ["seen.txt"])
            self.assertEqual(self.dump(tmp, str(here / "missing"))["path"], str(Path(tmp).resolve()))
            self.assertEqual(self.dump(tmp, "file://" + str(here))["path"], str(here.resolve()))

    def test_the_trash_view_lists_what_was_trashed_with_where_it_was(self):
        with tempfile.TemporaryDirectory() as tmp:
            here = Path(tmp, "here")
            here.mkdir()
            (here / "gone.txt").write_text("g")
            spec = Path(tmp, "ops.json")
            spec.write_text(json.dumps({"ops": [{"kind": "trash", "sources": [str(here / "gone.txt")]}]}))
            env = dict(os.environ, HOME=tmp, XDG_DATA_HOME=tmp + "/data", ZORIA_FILES_DRIVES="")
            subprocess.run([str(FILES), "--run-ops", str(spec)], env=env, check=True, capture_output=True, timeout=30)
            state = self.dump(tmp, "trash:///")
            self.assertEqual(state["path"], "trash:///")
            self.assertEqual([e["name"] for e in state["entries"]], ["gone.txt"])
            self.assertEqual(self.dump(tmp, str(here))["entries"], [])

    def test_move_here_through_the_window_with_a_taken_name_moves_nothing_unasked(self):
        with tempfile.TemporaryDirectory() as tmp:
            here, other = Path(tmp, "here"), Path(tmp, "other")
            here.mkdir()
            other.mkdir()
            (here / "f.txt").write_text("mine")
            (other / "f.txt").write_text("theirs")
            (other / "g.txt").write_text("g")
            state = self.dump(tmp, str(here), "--move-here", str(other / "f.txt"), str(other / "g.txt"))
            (job,) = state["queue"]
            self.assertEqual((job["kind"], job["state"], job["skipped"]), ("move", "done", ["f.txt"]))
            self.assertEqual(((here / "f.txt").read_text(), (other / "f.txt").read_text(), (here / "g.txt").read_text()), ("mine", "theirs", "g"))
            self.assertFalse((other / "g.txt").exists())


if __name__ == "__main__":
    unittest.main()


class DriveTrash(Base):
    """What is thrown away on another drive goes to that drive's own Trash (TOP/.Trash-UID), as the desktop's Trash
    standard says. The "drive" here is a folder on another filesystem that the test names; no real drive is touched."""

    def setUp(self):
        super().setUp()
        self.drive = self.other_filesystem()
        self.box.drives = str(self.drive)
        self.its_trash = self.drive / f".Trash-{os.getuid()}"

    def test_a_file_on_a_drive_goes_to_the_drives_own_trash_without_being_copied_home(self):
        b = self.box
        (self.drive / "sub").mkdir()
        f = self.drive / "sub/big film.mkv"
        f.write_bytes(os.urandom(300_000))
        inode = f.stat().st_ino
        (job,) = b.run({"kind": "trash", "sources": [str(f)]})
        self.assertEqual(job["state"], "done", job)
        kept = self.its_trash / "files/big film.mkv"
        self.assertEqual(kept.stat().st_ino, inode)                 # the very same file: renamed, not copied
        self.assertFalse((b.trash / "files").exists() and list((b.trash / "files").iterdir()))   # nothing went to the home Trash
        record = (self.its_trash / "info/big film.mkv.trashinfo").read_text()
        self.assertIn("Path=sub/big%20film.mkv\n", record)         # from the drive's top, so it holds wherever the drive is mounted
        self.assertEqual(oct(self.its_trash.stat().st_mode & 0o777), "0o700")
        self.assertEqual(job["moves"], [str(f), str(kept)])

    def test_it_comes_back_from_there_and_its_record_goes(self):
        b = self.box
        f = self.drive / "doc.txt"
        f.write_text("on the drive")
        b.run({"kind": "trash", "sources": [str(f)]})
        kept = self.its_trash / "files/doc.txt"
        (job,) = b.run({"kind": "restore", "sources": [str(kept)], "extra": [str(f)]})
        self.assertEqual((job["state"], f.read_text()), ("done", "on the drive"))
        self.assertEqual(list((self.its_trash / "files").iterdir()) + list((self.its_trash / "info").iterdir()), [])

    def test_home_files_still_go_to_the_home_trash_and_each_trash_numbers_its_own(self):
        b = self.box
        (b.a / "same.txt").write_text("home")
        (self.drive / "same.txt").write_text("drive")
        (self.drive / "d").mkdir()
        (self.drive / "d/same.txt").write_text("drive again")
        for path in (b.a / "same.txt", self.drive / "same.txt", self.drive / "d/same.txt"):
            (job,) = b.run({"kind": "trash", "sources": [str(path)]})
            self.assertEqual(job["state"], "done", job)
        self.assertEqual([p.name for p in (b.trash / "files").iterdir()], ["same.txt"])
        self.assertEqual(sorted(p.name for p in (self.its_trash / "files").iterdir()), ["same.2.txt", "same.txt"])
        self.assertEqual((b.trash / "files/same.txt").read_text(), "home")

    def test_a_drive_that_cannot_hold_a_trash_falls_back_to_the_home_one(self):
        if os.geteuid() == 0:
            self.skipTest("root writes everywhere")
        b = self.box
        f = self.drive / "locked/f.txt"
        f.parent.mkdir()
        f.write_text("f")
        self.drive.chmod(0o555)                                     # no room for a .Trash on its top
        self.addCleanup(self.drive.chmod, 0o755)
        (job,) = b.run({"kind": "trash", "sources": [str(f)]})
        self.assertEqual(job["state"], "done", job)
        self.assertEqual((b.trash / "files/f.txt").read_text(), "f")
        self.assertFalse(f.exists() or self.its_trash.exists())

    def test_the_trash_view_shows_every_trash_as_one_and_empties_them_all(self):
        b = self.box
        (b.a / "from home.txt").write_text("h")
        (self.drive / "from drive.txt").write_text("d")
        b.run({"kind": "trash", "sources": [str(b.a / "from home.txt"), str(self.drive / "from drive.txt")]})
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", HOME=str(b.tmp), XDG_DATA_HOME=str(b.data), XDG_CONFIG_HOME=str(b.tmp / "config"),
                   XDG_STATE_HOME=str(b.tmp / "state"), XDG_CACHE_HOME=str(b.tmp / "cache"), ZORIA_FILES_DRIVES=str(self.drive), ZORIA_FILES_ROOT=str(b.tmp))
        r = subprocess.run([str(FILES), "trash:///", "--dump-json"], env=env, capture_output=True, text=True, timeout=30)
        state = json.loads(r.stdout)
        self.assertEqual(sorted(e["name"] for e in state["entries"]), ["from drive.txt", "from home.txt"])
        r = subprocess.run([str(FILES), "trash:///", "--action", "restore", str(self.its_trash / "files/from drive.txt")], env=env, capture_output=True, text=True, timeout=30)
        self.assertTrue(json.loads(r.stdout)["ran"])
        self.assertEqual((self.drive / "from drive.txt").read_text(), "d")       # back on its drive, at the place its record named
        self.assertEqual([e["name"] for e in json.loads(r.stdout)["state"]["entries"]], ["from home.txt"])


class RoomAndPause(Base):
    def run_with(self, *ops, free=None, chunk=None):
        b = self.box
        spec = b.tmp / "ops.json"
        spec.write_text(json.dumps({"ops": list(ops)}))
        env = dict(os.environ, XDG_DATA_HOME=str(b.data), HOME=str(b.tmp), QT_QPA_PLATFORM="offscreen", ZORIA_FILES_DRIVES="")
        if free is not None:
            env["ZORIA_FILES_FREE"] = str(free)
        if chunk:
            env["ZORIA_FILES_CHUNK"] = str(chunk)
        r = subprocess.run([str(FILES), "--run-ops", str(spec)], env=env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        return json.loads(r.stdout)

    def test_a_copy_that_cannot_fit_writes_nothing(self):
        b = self.box
        (b.a / "big.bin").write_bytes(os.urandom(500_000))
        (b.a / "small.txt").write_text("s")
        op = {"kind": "copy", "sources": [str(b.a / "small.txt"), str(b.a / "big.bin")], "dest": str(b.b)}
        (job,) = self.run_with(op, free=400_000)
        self.assertEqual(job["state"], "failed", job)
        self.assertIn("Not enough room in b: 488.3 kB needed, 390.6 kB free", job["message"])
        self.assertEqual(list(b.b.iterdir()), [])                   # not even the small one: room is asked about first, for all of it
        self.assertEqual(job["done"], 0)
        (job,) = self.run_with(op, free=500_001)                   # exactly enough: it goes
        self.assertEqual((job["state"], sorted(p.name for p in b.b.iterdir())), ("done", ["big.bin", "small.txt"]))

    def test_a_move_within_one_drive_needs_no_room_and_one_across_does(self):
        b = self.box
        (b.a / "big.bin").write_bytes(os.urandom(300_000))
        (job,) = self.run_with({"kind": "move", "sources": [str(b.a / "big.bin")], "dest": str(b.b)}, free=10)
        self.assertEqual(job["state"], "done", job)                # a rename: nothing new is written
        far = self.other_filesystem()
        (job,) = self.run_with({"kind": "move", "sources": [str(b.b / "big.bin")], "dest": str(far)}, free=10)
        self.assertEqual(job["state"], "failed", job)
        self.assertIn("Not enough room", job["message"])
        self.assertTrue((b.b / "big.bin").exists() and list(far.iterdir()) == [])

    def test_a_paused_job_stands_still_and_finishes_when_let_go(self):
        b = self.box
        data = os.urandom(1_200_000)
        (b.a / "big.bin").write_bytes(data)
        (b.a / "dir").mkdir()
        for n in range(40):
            (b.a / "dir" / f"{n}").write_text("x")
        copy, delete = self.run_with({"kind": "copy", "sources": [str(b.a / "big.bin")], "dest": str(b.b), "pause": True},
                                     {"kind": "delete", "sources": [str(b.a / "dir")]}, chunk=4096)
        self.assertTrue(copy["stoodStill"], copy)                  # two readings a while apart: not a byte further
        self.assertEqual((copy["state"], copy["paused"], (b.b / "big.bin").read_bytes() == data), ("done", False, True))
        self.assertEqual(delete["state"], "done")                  # the one after it waited its turn and then ran
        self.assertFalse((b.a / "dir").exists())
        self.assertEqual(b.leftovers(), [])
