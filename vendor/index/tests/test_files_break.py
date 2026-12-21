"""INDEX, attacked: each test here is a way it once lost, hid or stood still on someone's files (2026-12-22). What is
checked is what is on the disk afterwards. Temporary homes only; "another drive" is /dev/shm, a full one a small tmpfs
in a namespace of its own."""
import json
import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FILES = Path(os.environ.get("ZORIA_FILES_BIN") or ROOT / "bin/index")
SHM = Path("/dev/shm")


def setUpModule():
    if not os.environ.get("ZORIA_FILES_BIN"):
        subprocess.run(["sh", str(ROOT / "build.sh")], check=True, stdout=subprocess.DEVNULL)


def names(root):
    return sorted(str(p.relative_to(root)) for p in Path(root).rglob("*"))


class Home(unittest.TestCase):
    def setUp(self):
        self.home = Path(tempfile.mkdtemp(prefix="index-break-")).resolve()
        self.addCleanup(self.clear, self.home)
        self.a, self.b = self.home / "a", self.home / "b"
        self.a.mkdir()
        self.b.mkdir()

    @staticmethod
    def clear(d):
        for p, dirs, _ in os.walk(d):
            os.chmod(p, 0o700)
        shutil.rmtree(d, ignore_errors=True)

    def far(self):
        if not SHM.is_dir() or not os.access(SHM, os.W_OK) or SHM.stat().st_dev == self.home.stat().st_dev:
            self.skipTest("no second file system here")
        d = Path(tempfile.mkdtemp(prefix="index-break-", dir=SHM))
        self.addCleanup(self.clear, d)
        return d

    def env(self, **more):
        env = {k: v for k, v in os.environ.items() if not k.startswith(("ZORIA_", "ZAIAC_", "REVISH_"))}
        h = str(self.home)
        env.update(QT_QPA_PLATFORM="offscreen", HOME=h, XDG_DATA_HOME=h + "/.local/share", XDG_CONFIG_HOME=h + "/.config", XDG_STATE_HOME=h + "/.local/state",
                   XDG_CACHE_HOME=h + "/.cache", ZORIA_FILES_DRIVES="", ZORIA_FILES_ROOT=h + "/no-root", ZORIA_FILES_GVFS=h + "/no-servers", ASAN_OPTIONS="detect_leaks=0", **more)
        return env

    def job(self, kind, *sources, dest="", **more):
        spec = self.home / "ops.json"
        spec.write_text(json.dumps({"ops": [{"kind": kind, "sources": [str(s) for s in sources], "dest": str(dest), **more}]}))
        r = subprocess.run([str(FILES), "--run-ops", str(spec)], env=self.env(), capture_output=True, text=True, timeout=60, stdin=subprocess.DEVNULL)
        spec.unlink()
        self.assertEqual(r.returncode, 0, r.stderr)
        return json.loads(r.stdout)[0]

    def window(self, *args, **more):
        r = subprocess.run([str(FILES), *map(str, args)], env=self.env(**more), capture_output=True, text=True, timeout=60, stdin=subprocess.DEVNULL)
        self.assertEqual(r.returncode, 0, r.stderr)
        return json.loads(r.stdout)

    def trashed(self):
        return names(self.home / ".local/share/Trash/files")


class Queue(Home):
    def test_a_read_only_folder_is_never_lost_on_its_way_to_the_trash(self):
        far = self.far()
        for top in (far / "module", self.a / "module"):                         # another drive, and the same one
            (top / "sub").mkdir(parents=True)
            (top / "sub/precious").write_text("precious")
            top.chmod(0o555)
            j = self.job("trash", top)
            self.assertEqual(j["state"], "done", j)
            self.assertFalse(top.exists())
        self.assertEqual(self.trashed(), ["module", "module.2", "module.2/sub", "module.2/sub/precious", "module/sub", "module/sub/precious"])
        files = self.home / ".local/share/Trash/files"
        self.assertEqual((files / "module").stat().st_mode & 0o777, 0o555)      # as it was
        j = self.job("delete", files / "module", extra=[str(files.parent / "info/module.trashinfo")])
        self.assertEqual((j["state"], (files / "module").exists()), ("done", False), j)      # and the Trash can be emptied of it

    def test_a_drive_that_fills_up_costs_nothing(self):
        for i in range(40):                                                     # they fit by their sizes, not by the drive's blocks
            (self.a / f"{i:02}").write_text(f"{i:02}" * 50)
        spec = self.home / "ops.json"
        spec.write_text(json.dumps({"ops": [{"kind": "move", "sources": [str(p) for p in sorted(self.a.iterdir())], "dest": str(self.b)}]}))
        r = subprocess.run(["unshare", "-rm", "sh", "-c", 'mount -t tmpfs -o size=64k none "$1" && "$2" --run-ops "$3" && find "$1" -type f -size 0 && find "$1" -type f | wc -l',
                            "sh", str(self.b), str(FILES), str(spec)], env=self.env(), capture_output=True, text=True, timeout=60)
        if r.returncode:
            self.skipTest("no namespace of one's own here: " + r.stderr[-120:])
        said, *rest = r.stdout.splitlines()
        self.assertEqual(json.loads(said)[0]["state"], "failed")
        self.assertEqual(len(rest), 1, rest)                                    # no empty files over there
        self.assertEqual(int(rest[0]) + len(names(self.a)), 40)                 # each one whole, on one side or the other
        self.assertIn("No space", said)

    def test_a_slash_at_the_end_is_the_folder_itself(self):
        (self.a / "new").write_text("n")
        (self.b / "precious").write_text("p")
        j = self.job("copy", str(self.a) + "/", dest=self.b, policy="replace")
        self.assertEqual((j["state"], names(self.b)), ("done", ["a", "a/new", "precious"]), j)
        self.job("trash", str(self.a) + "/")
        self.assertEqual(self.trashed(), ["a", "a/new"])

    def test_the_trash_does_not_go_into_itself(self):
        (self.home / ".local/share").mkdir(parents=True)
        (self.home / ".local/keep").write_text("k")
        j = self.job("trash", self.home / ".local")
        self.assertEqual(j["state"], "failed")
        self.assertIn("holds the Trash", j["message"])
        self.assertEqual((self.trashed(), (self.home / ".local/keep").exists()), ([], True))

    def test_a_move_to_another_drive_keeps_links_times_and_can_be_cancelled(self):
        far = self.far()
        (far / "real").write_text("real")
        (far / "link").symlink_to("real")
        os.utime(far / "real", (10**9, 10**9))
        self.job("move", far / "link", far / "real", dest=self.b)
        self.assertEqual(os.readlink(self.b / "link"), "real")
        self.assertEqual(int((self.b / "real").stat().st_mtime), 10**9)
        (far / "big").write_bytes(b"x" * (8 << 20))
        j = self.job("move", far / "big", dest=self.b, cancelAtBytes=2 << 20)
        self.assertEqual((j["state"], (far / "big").exists(), (self.b / "big").exists()), ("cancelled", True, False), j)
        self.assertEqual(names(self.b), ["link", "real"])

    def test_what_cannot_be_copied_is_said(self):
        (self.a / "shut").mkdir()
        (self.a / "shut/x").write_text("x")
        (self.a / "shut").chmod(0)
        j = self.job("copy", self.a, dest=self.b)
        self.assertEqual((j["state"], names(self.b)), ("failed", []), j)
        (self.a / "shut").chmod(0o755)
        with open(os.fsencode(str(self.a)) + b"/zdj\xeacie", "wb") as f:       # a name from before UTF-8
            f.write(b"x")
        j = self.job("copy", self.a, dest=self.b)
        self.assertEqual((j["state"], names(self.b)), ("failed", []), j)
        self.assertIn("UTF-8", j["message"])

    def test_a_pipe_is_not_lost_in_a_move_to_another_drive(self):
        far = self.far()
        (far / "d").mkdir()
        os.mkfifo(far / "d/pipe")
        j = self.job("move", far / "d", dest=self.b)
        self.assertEqual((j["state"], (far / "d/pipe").exists(), names(self.b)), ("failed", True, []), j)

    def test_the_longest_names_can_be_copied_moved_and_trashed(self):
        far = self.far()
        long = "ż" * 124 + ".txt"
        (self.a / long).write_text("long")
        for j in (self.job("copy", self.a / long, dest=self.b), self.job("copy", self.a / long, dest=self.a),
                  self.job("move", self.b / long, dest=far), self.job("trash", self.a / long)):
            self.assertEqual(j["state"], "done", j)
        self.assertEqual(names(far), [long])
        self.assertEqual(len(names(self.a)), 1)
        self.assertTrue(names(self.a)[0].endswith("ż (2).txt"))
        info = next((self.home / ".local/share/Trash/info").iterdir()).read_text()
        self.assertIn("%C5%BC" * 124 + ".txt\n", info)                          # it goes back under its whole name

    @unittest.skipUnless(shutil.which("zip") and shutil.which("bsdtar"), "zip and bsdtar")
    def test_a_locked_archive_fails_and_does_not_wait_for_ever(self):
        (self.a / "f").write_text("f")
        subprocess.run(["zip", "-q", "-P", "x", "e.zip", "f"], cwd=self.a, check=True)
        j = self.job("extract", self.a / "e.zip", dest=self.b)
        self.assertEqual((j["state"], names(self.b)), ("failed", []))
        self.assertIn("password", j["message"])

    def test_an_archive_with_a_read_only_folder_comes_out(self):
        (self.a / "module").mkdir()
        (self.a / "module/f").write_text("f")
        (self.a / "module").chmod(0o555)
        subprocess.run(["tar", "-C", str(self.a), "-czf", str(self.home / "m.tar.gz"), "module"], check=True)
        j = self.job("extract", self.home / "m.tar.gz", dest=self.b)
        self.assertEqual((j["state"], names(self.b)), ("done", ["module", "module/f"]), j)


class Window(Home):
    def test_renaming_many_leaves_no_one_under_a_hidden_name(self):
        for n in ("a.txt", "b.txt"):
            (self.a / n).write_text(n)
        self.window(self.a, "--action", "rename-many", self.a / "a.txt", self.a / "b.txt", ZORIA_FILES_ANSWER="ż" * 130 + "#")
        self.assertEqual(names(self.a), ["a.txt", "b.txt"])

    def test_what_the_filter_hides_is_not_deleted(self):
        for n in ("keep.txt", "old-1", "old-2"):
            (self.a / n).write_text(n)
        for view in ("list", "icons"):
            self.window(self.a, "--view", view, "--action", "select-all", "--then", "filter:=old", "--then", "trash", "--then", "undo", "--then", "select-all", "--then", "trash")
            self.assertEqual(names(self.a), ["keep.txt"], view)
            for p in list((self.home / ".local/share/Trash").rglob("old*")):
                p.unlink()
            for n in ("old-1", "old-2"):
                (self.a / n).write_text(n)

    def test_a_paste_is_what_was_copied_last_wherever_that_was(self):
        (self.a / "first").write_text("1")
        (self.a / "second").write_text("2")
        self.window(self.a, "--action", "cut", self.a / "first", "--then", "elsewhere:=" + str(self.a / "second"), "--then", "paste")
        self.assertEqual(names(self.a), ["first", "second", "second (2)"])

    def test_undoing_a_replace_gives_the_replaced_one_back(self):
        for act, view in (("copy", "list"), ("cut", "icons")):
            for d, text in ((self.a, "new"), (self.b, "old")):
                (d / "note").write_text(text)
                (d / "set").mkdir(exist_ok=True)
                (d / "set" / text).write_text(text)
            args = [self.a, "--split", self.b, "--view", view, "--action", "copy-to-other" if act == "copy" else "move-to-other", self.a / "note", self.a / "set"]
            done = self.window(*args, ZORIA_FILES_ANSWER="Replace")
            self.assertEqual(((self.b / "note").read_text(), names(self.b)), ("new", ["note", "set", "set/new"]), (act, done["state"]["queue"]))
            self.assertEqual((self.a / "note").exists(), act == "copy")
            self.clear(self.home / ".local")
            for d in (self.a, self.b):
                self.clear(d)
                d.mkdir()
            for d, text in ((self.a, "new"), (self.b, "old")):
                (d / "note").write_text(text)
                (d / "set").mkdir()
                (d / "set" / text).write_text(text)
            self.window(*args, "--then", "undo", ZORIA_FILES_ANSWER="Replace")
            self.assertEqual(((self.b / "note").read_text(), names(self.b)), ("old", ["note", "set", "set/old"]), act)
            self.assertEqual(((self.a / "note").read_text(), names(self.a)), ("new", ["note", "set", "set/new"]), act)
            self.assertEqual(self.trashed(), ["note.2", "set.2", "set.2/new"] if act == "copy" else [], act)   # the copy itself; the old ones are out of it
            self.clear(self.home / ".local")

    def test_a_folder_of_thousands_is_selected_at_once(self):
        for i in range(4000):
            (self.a / f"{i}.txt").touch()
        t = time.monotonic()
        self.window(self.a, "--action", "select-all", "--then", "trash")
        self.assertLess(time.monotonic() - t, 20)                               # it was half a minute, and four times that for twice as many
        self.assertEqual(names(self.a), [])


if __name__ == "__main__":
    unittest.main()
