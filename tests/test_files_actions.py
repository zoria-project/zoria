"""What a right click offers in INDEX, the file manager (ROADMAP 40): RAVEN, LOCKET, NOX, quick look and archives, for
which selection, and what each one starts. The window runs offscreen with a root of stand-in scripts that only write
down how they were called: the real shell, gpg and NOX are never reached."""
import json
import os
import subprocess
import tarfile
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FILES = Path(os.environ.get("REVISH_FILES_BIN") or ROOT / "bin/revish-files")      # another build of it (one with sanitizers), when asked

STUB = """#!/bin/sh
# a stand-in: one line a call, each argument in brackets
{ printf '%s' "$(basename "$0" .sh)"; for a in "$@"; do printf ' [%s]' "$a"; done; echo; } >> "$CALLS"
"""
LOCKET = STUB + """case "$1" in
    key) [ -n "$NO_KEY" ] && echo '{}' || echo '{"fp":"AAAA1111","uid":"LOCKET <locket@localhost>","created":"2026-12-05"}' ;;
    recipients) [ -n "$NO_KEY" ] || { echo '{"fp":"AAAA1111","uid":"LOCKET"}'; echo '{"fp":"BBBB2222","uid":"Ada <ada@example.org>"}'; } ;;
    lock) for f in "$@"; do case "$f" in /*) echo locked > "$f.gpg"; echo "ok lock $f.gpg" ;; esac; done ;;
esac
"""


def setUpModule():
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "files"], check=True)


class Base(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.tmp = Path(t.name)
        self.here = self.tmp / "here"
        self.here.mkdir()
        self.fake = self.tmp / "root"
        (self.fake / "scripts").mkdir(parents=True)
        for name in ("raven-send", "nox-send", "quicklook"):
            (self.fake / "scripts" / (name + ".sh")).write_text(STUB)
        (self.fake / "scripts/locket-files.sh").write_text(LOCKET)
        self.calls = self.tmp / "calls"
        for name in ("a.txt", "b c.md", "-dash.txt", "sealed.gpg", "other.pgp"):
            (self.here / name).write_text(name)
        (self.here / "folder").mkdir()
        for n in (1, 2):
            with tarfile.open(self.here / f"pack{n}.tar.gz", "w:gz") as t:
                t.add(self.here / "a.txt", f"inside{n}.txt")

    def run_files(self, *args, root=None, **extra):
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", REVISH_FILES_DRIVES="", HOME=str(self.tmp), XDG_DATA_HOME=str(self.tmp / "data"),
                   XDG_CONFIG_HOME=str(self.tmp / "config"), XDG_STATE_HOME=str(self.tmp / "state"), XDG_CACHE_HOME=str(self.tmp / "cache"),
                   REVISH_FILES_ROOT=str(root or self.fake), CALLS=str(self.calls), **extra)
        r = subprocess.run([str(FILES), *map(str, args)], env=env, capture_output=True, text=True, timeout=40)
        self.assertEqual(r.returncode, 0, r.stderr)
        return json.loads(r.stdout)

    def offered(self, *names, where=None, **extra):
        acts = self.run_files(where or self.here, "--list-actions", *[self.here / n for n in names], **extra)["all"]
        return {a["id"]: a for a in acts}

    def do(self, action, *names, **extra):
        out = self.run_files(self.here, "--action", action, *[self.here / n for n in names], **extra)
        self.assertTrue(out["ran"], action)
        return out["state"], (self.calls.read_text().splitlines() if self.calls.exists() else [])



class Actions(Base):
    # ---------------------------------------------------------------- what is offered
    def test_one_file_gets_everything_that_fits_a_file(self):
        acts = self.offered("a.txt")
        for want in ("open", "quick-look", "compress", "raven-send", "locket-lock", "locket-lock-for:BBBB2222", "locket-lock-password",
                     "locket-sign", "locket-verify", "nox-send", "nox-summarise", "nox-rename", "copy", "cut", "rename", "copy-path", "trash",
                     "new-folder", "terminal"):
            self.assertIn(want, acts)
        for never in ("extract", "locket-unlock", "locket-key", "open-window", "restore", "delete", "empty-trash", "paste"):   # nothing copied: no Paste
            self.assertNotIn(never, acts)
        self.assertEqual((acts["locket-lock"]["menu"], acts["nox-summarise"]["menu"], acts["raven-send"]["menu"]), ("LOCKET", "NOX", ""))
        self.assertEqual(acts["locket-lock-for:BBBB2222"]["label"], "Lock for Ada <ada@example.org>")
        self.assertEqual(acts["quick-look"]["label"], "Quick look")

    def test_a_folder_is_sent_whole_but_not_locked_or_renamed_by_content(self):
        acts = self.offered("folder")
        self.assertTrue({"open", "open-window", "quick-look", "compress", "nox-send", "nox-summarise", "trash", "raven-send"} <= set(acts))
        self.assertFalse({"nox-rename", "extract"} & set(acts))
        self.assertFalse([a for a in acts if a.startswith("locket")])
        mixed = self.offered("folder", "a.txt")
        self.assertFalse({"locket-lock", "nox-summarise", "rename", "quick-look"} & set(mixed))
        self.assertTrue({"nox-send", "raven-send"} <= set(mixed))

    def test_several_files(self):
        acts = self.offered("a.txt", "b c.md")
        self.assertTrue({"raven-send", "locket-lock", "locket-sign", "nox-send", "compress", "copy", "trash"} <= set(acts))
        self.assertFalse({"nox-summarise", "nox-rename", "rename", "quick-look", "locket-unlock", "extract"} & set(acts))

    def test_locked_files_can_be_unlocked_only_when_all_of_them_are(self):
        self.assertIn("locket-unlock", self.offered("sealed.gpg"))
        self.assertIn("locket-unlock", self.offered("sealed.gpg", "other.pgp"))
        self.assertNotIn("locket-unlock", self.offered("sealed.gpg", "a.txt"))

    def test_archives_can_be_extracted_one_or_several(self):
        self.assertEqual(self.offered("pack1.tar.gz")["extract"]["label"], "Extract Here")
        self.assertEqual(self.offered("pack1.tar.gz", "pack2.tar.gz")["extract"]["label"], "Extract 2 Archives Here")
        self.assertNotIn("extract", self.offered("pack1.tar.gz", "a.txt"))

    def test_without_a_key_locket_offers_to_make_one(self):
        acts = self.offered("a.txt", NO_KEY="1")
        self.assertTrue({"locket-key", "locket-lock-password", "locket-verify"} <= set(acts))
        self.assertFalse({"locket-lock", "locket-sign"} & set(acts))
        self.assertFalse([a for a in acts if a.startswith("locket-lock-for")])

    def test_without_the_scripts_their_actions_are_not_there(self):
        bare = self.tmp / "bare"
        bare.mkdir()
        acts = self.run_files(self.here, "--list-actions", self.here / "a.txt", root=bare)["all"]
        ids = {a["id"] for a in acts}
        self.assertFalse([i for i in ids if i.startswith(("raven", "locket", "nox", "quick"))])
        self.assertTrue({"open", "compress", "copy", "trash"} <= ids)

    def test_nothing_selected_and_the_trash(self):
        self.assertEqual(set(self.offered()), {"new-folder", "new-file", "template:=text", "template:=markdown", "template:=script", "terminal", "select-all",
                          "select-pattern", "split", "new-tab", "pin-here", "properties"})          # nothing copied: no Paste
        self.do("trash", "a.txt")
        in_trash = self.run_files("trash:///", "--list-actions")["all"]
        self.assertEqual([a["id"] for a in in_trash], ["empty-trash"])
        state = self.run_files("trash:///", "--dump-json")
        self.assertEqual([e["name"] for e in state["entries"]], ["a.txt"])

    # ---------------------------------------------------------------- what each one starts
    def test_raven_nox_and_quick_look_get_the_files_as_they_are_named(self):
        _, calls = self.do("raven-send", "a.txt", "b c.md", "-dash.txt")
        self.assertEqual(calls[-1], f"raven-send [{self.here}/-dash.txt] [{self.here}/a.txt] [{self.here}/b c.md]")
        _, calls = self.do("nox-send", "folder", "b c.md")
        self.assertEqual(calls[-1], f"nox-send [{self.here}/folder] [{self.here}/b c.md]")
        _, calls = self.do("nox-summarise", "b c.md")
        self.assertEqual(calls[-1], f"nox-send [--summarise] [{self.here}/b c.md]")
        _, calls = self.do("nox-rename", "b c.md")
        self.assertEqual(calls[-1], f"nox-send [--rename] [{self.here}/b c.md]")
        _, calls = self.do("quick-look", "b c.md")
        self.assertEqual(calls[-1], f"quicklook [{self.here}/b c.md]")

    def test_space_looks_at_the_file_the_pointer_is_on_and_selects_nothing(self):
        # the first row (-dash.txt) is the selected one; the pointer is on another
        for view in ("list", "icons"):
            self.calls.unlink(missing_ok=True)
            state = self.run_files(self.here, "--view", view, "--look-at", self.here / "b c.md", "--dump-json")
            self.assertEqual(self.calls.read_text().splitlines(), [f"quicklook [{self.here}/b c.md]"], view)
            self.assertNotIn(str(self.here / "b c.md"), state["selected"])        # looked at, not selected
        self.calls.unlink()
        state = self.run_files(self.here, "--look-at", "", "--dump-json")         # the pointer on no row: the selected file
        self.assertEqual(len(self.calls.read_text().splitlines()), 1)
        self.assertIn("quicklook [", self.calls.read_text())

    def test_locket_verbs_and_the_folder_shows_what_locket_made(self):
        state, calls = self.do("locket-lock", "a.txt", "b c.md")
        self.assertEqual(calls[-1], f"locket-files [lock] [--notify] [--] [{self.here}/a.txt] [{self.here}/b c.md]")
        names = [e["name"] for e in state["entries"]]
        self.assertIn("a.txt.gpg", names)                         # read again once LOCKET had finished
        self.assertIn("b c.md.gpg", names)
        self.assertEqual((self.here / "a.txt").read_text(), "a.txt")
        for action, verb in (("locket-lock-for:BBBB2222", "[lock] [--for] [BBBB2222]"), ("locket-lock-password", "[lock] [--password]"),
                             ("locket-sign", "[sign]"), ("locket-verify", "[verify]")):
            _, calls = self.do(action, "-dash.txt")
            self.assertEqual(calls[-1], f"locket-files {verb} [--notify] [--] [{self.here}/-dash.txt]", action)
        _, calls = self.do("locket-unlock", "sealed.gpg", "other.pgp")
        self.assertEqual(calls[-1], f"locket-files [unlock] [--notify] [--] [{self.here}/other.pgp] [{self.here}/sealed.gpg]")
        _, calls = self.do("locket-key", "a.txt", NO_KEY="1")
        self.assertEqual(calls[-1], "locket-files [key] [--make]")

    def test_extract_and_trash_go_through_the_queue(self):
        state, _ = self.do("extract", "pack1.tar.gz", "pack2.tar.gz")
        self.assertEqual([(j["kind"], j["state"]) for j in state["queue"]], [("extract", "done"), ("extract", "done")])
        self.assertEqual(((self.here / "inside1.txt").read_text(), (self.here / "inside2.txt").read_text()), ("a.txt", "a.txt"))
        state, _ = self.do("extract", "pack1.tar.gz")             # again: beside the first, never over it
        self.assertEqual(state["queue"][0]["results"], [str(self.here / "inside1 (2).txt")])
        state, _ = self.do("trash", "b c.md", "folder")
        self.assertEqual((state["queue"][0]["kind"], state["queue"][0]["state"]), ("trash", "done"))
        self.assertFalse((self.here / "b c.md").exists() or (self.here / "folder").exists())
        self.assertEqual(sorted(p.name for p in (self.tmp / "data/Trash/files").iterdir()), ["b c.md", "folder"])
        self.assertNotIn("b c.md", [e["name"] for e in state["entries"]])

    def test_an_action_that_is_not_offered_does_nothing(self):
        out = self.run_files(self.here, "--action", "locket-unlock", self.here / "a.txt")
        self.assertFalse(out["ran"])
        out = self.run_files(self.here, "--action", "format-disk", self.here / "a.txt")
        self.assertFalse(out["ran"])
        started = [c for c in self.calls.read_text().splitlines() if not c.startswith(("locket-files [key]", "locket-files [recipients]"))]
        self.assertEqual(started, [])                             # LOCKET was only asked what it has

    def test_the_real_scripts_take_what_the_actions_send(self):
        # the stand-ins above are only as good as the real scripts' own usage lines
        for script, words in (("raven-send.sh", ("raven-send.sh PATH...",)), ("nox-send.sh", ("[--summarise | --rename] PATH...",)),
                              ("quicklook.sh", ("quicklook.sh PATH",)),
                              ("locket-files.sh", ("lock [--for FP]... FILE...", "lock --password FILE...", "unlock FILE.gpg...", "sign FILE...",
                                                   "verify FILE...", "key --make", "recipients", "--notify"))):
            text = (ROOT / "scripts" / script).read_text()
            for w in words:
                self.assertIn(w, text, script)


if __name__ == "__main__":
    unittest.main()


RAVEN_STATE = {"on": True, "running": True, "dir": "@INBOX@", "error": "",
               "peers": [{"id": "p-ada", "name": "ada-laptop", "addr": "192.0.2.7", "port": 4777, "fp": "AA", "known": True},
                         {"id": "p-bob", "name": "bob desk", "addr": "192.0.2.8", "port": 4777, "fp": "BB", "known": False}],
               "transfers": [{"id": "t1", "way": "out", "done": 50, "total": 200, "state": "going", "label": "", "paths": [], "text": ""},
                             {"id": "t2", "way": "in", "done": 9, "total": 9, "state": "done", "label": "photo.png from ada-laptop",
                              "paths": ["@INBOX@/photo.png"], "text": ""},
                             {"id": "t3", "way": "out", "done": 0, "total": 5, "state": "failed", "label": "to bob desk", "paths": [], "text": "refused"}]}
RAVEN_DRIVE = STUB + """case "$1" in
    state) cat "$RAVEN_STATE_FILE" ;;
    send) shift; who=$1; shift; echo "ok sent $# to $who" ;;
esac
"""


class RavenPlaces(Base):
    """RAVEN's computers as places in the sidebar: files dropped on one are sent to it (scripts/raven-drive.sh, here a
    stand-in that answers with a made-up network and writes down what it was asked to send)."""

    def setUp(self):
        super().setUp()
        (self.fake / "scripts/raven-drive.sh").write_text(RAVEN_DRIVE)
        self.inbox = self.tmp / "inbox"
        self.state_file = self.tmp / "raven.json"
        self.set_state(RAVEN_STATE)

    def set_state(self, state):
        self.state_file.write_text(json.dumps(state).replace("@INBOX@", str(self.inbox)) + "\n")

    def run_files(self, *args, **extra):
        return super().run_files(*args, RAVEN_STATE_FILE=str(self.state_file), **extra)

    def sends(self):
        return [c for c in (self.calls.read_text().splitlines() if self.calls.exists() else []) if c.startswith("raven-drive [send]")]

    def test_the_computers_raven_sees_are_places(self):
        state = self.run_files(self.here, "--dump-json")
        places = [(p["label"], p["path"]) for p in state["places"]]
        self.assertEqual(places[-4:], [("RAVEN", ""), ("Received", str(self.inbox)), ("ada-laptop", "raven://p-ada"), ("bob desk", "raven://p-bob")])
        self.assertTrue(self.inbox.is_dir())
        self.assertIn(("Places", ""), places)
        self.assertIn(("Devices", ""), places)
        self.set_state(dict(RAVEN_STATE, peers=[]))
        places = [p["label"] for p in self.run_files(self.here, "--dump-json")["places"]]
        self.assertEqual(places[-3:], ["RAVEN", "Received", "No one on the network"])
        for off in (dict(RAVEN_STATE, on=False), {}):              # switched off, or the shell does not answer: no section
            self.set_state(off)
            self.assertNotIn("RAVEN", [p["label"] for p in self.run_files(self.here, "--dump-json")["places"]])

    def test_files_and_folders_dropped_on_a_computer_are_sent_to_it(self):
        state = self.run_files(self.here, "--drop-on", "raven://p-bob", self.here / "a.txt", self.here / "b c.md", self.here / "folder", "--dump-json")
        self.assertEqual(self.sends(), [f"raven-drive [send] [p-bob] [{self.here}/a.txt] [{self.here}/b c.md] [{self.here}/folder]"])
        self.assertEqual(state["status"], "ok sent 3 to p-bob")
        self.assertEqual(state["queue"], [])                       # RAVEN does the sending, not the copy queue
        self.assertTrue((self.here / "a.txt").exists())
        self.calls.unlink()
        (self.here / "link").symlink_to(self.here / "folder")       # a link to a folder is not followed out
        state = self.run_files(self.here, "--drop-on", "raven://p-bob", self.here / "link", "--dump-json")
        self.assertEqual((self.sends(), state["status"]), ([], "Nothing RAVEN can send"))

    def test_a_computer_opens_as_ravens_own_queue(self):
        state = self.run_files("raven://p-ada", "--dump-json")
        self.assertEqual((state["path"], state["title"]), ("raven://p-ada", "RAVEN: ada-laptop — INDEX"))
        self.assertEqual([e["name"] for e in state["entries"]], ["to bob desk", "photo.png from ada-laptop", "Sending…"])   # the newest first
        self.assertEqual(state["status"], "Drop files here, or paste them, to send them to ada-laptop")
        acts = self.run_files("raven://p-ada", "--list-actions")["all"]
        self.assertEqual([a["id"] for a in acts], ["raven-paste"])   # nothing here can be renamed, trashed or pasted into
        self.assertEqual(acts[0]["label"], "Send What Was Copied to ada-laptop")
        # dropped on the open view: to that computer
        self.run_files("raven://p-ada", "--drop-on", "", self.here / "a.txt", "--dump-json")
        self.assertEqual(self.sends(), [f"raven-drive [send] [p-ada] [{self.here}/a.txt]"])

    def test_the_right_click_names_the_computers(self):
        acts = self.offered("a.txt", "b c.md")
        self.assertEqual((acts["raven-to:p-ada"]["label"], acts["raven-to:p-ada"]["menu"]), ("Send to ada-laptop", "RAVEN"))
        self.assertEqual((acts["raven-send"]["label"], acts["raven-send"]["menu"]), ("Choose in RAVEN's Panel…", "RAVEN"))
        self.assertIn("raven-to:p-ada", self.offered("folder"))           # a folder goes whole
        self.do("raven-to:p-bob", "-dash.txt")
        self.assertEqual(self.sends(), [f"raven-drive [send] [p-bob] [{self.here}/-dash.txt]"])

    def test_drops_on_folders_places_and_the_trash_are_queued_jobs(self):
        other = self.tmp / "other"
        other.mkdir()
        (other / "new.txt").write_text("new")
        (other / "a.txt").write_text("theirs")
        state = self.run_files(self.here, "--drop-on", "", other / "new.txt", other / "a.txt", "--dump-json")     # on the view: copied in
        (job,) = state["queue"]
        self.assertEqual((job["kind"], job["state"], job["skipped"]), ("copy", "done", ["a.txt"]))           # a taken name is never written over
        self.assertEqual(((self.here / "new.txt").read_text(), (self.here / "a.txt").read_text(), (other / "new.txt").read_text()), ("new", "a.txt", "new"))
        state = self.run_files(self.here, "--drop-on", self.here / "folder", other / "new.txt", "--move", "--dump-json")   # on a folder's row, with Shift
        self.assertEqual((state["queue"][0]["kind"], (self.here / "folder/new.txt").read_text(), (other / "new.txt").exists()), ("move", "new", False))
        state = self.run_files(self.here, "--drop-on", self.here, self.here / "b c.md", "--dump-json")       # where it already is: nothing
        self.assertEqual(state["queue"], [])
        state = self.run_files(self.here, "--drop-on", "trash:///", self.here / "b c.md", "--dump-json")
        self.assertEqual((state["queue"][0]["kind"], (self.here / "b c.md").exists()), ("trash", False))
        state = self.run_files(self.here, "--drop-on", self.here / "a.txt", other / "a.txt", "--dump-json")  # on a file: nowhere
        self.assertEqual((state["queue"], (self.here / "a.txt").read_text()), ([], "a.txt"))

    def test_the_real_script_asks_only_the_shell(self):
        text = (ROOT / "scripts/raven-drive.sh").read_text()
        self.assertEqual(subprocess.run(["sh", "-n", str(ROOT / "scripts/raven-drive.sh")]).returncode, 0)
        for w in ("raven-drive.sh state", "raven-drive.sh send PEER PATH...", "ipc call raven", "ipc add", "ipc sendTo"):
            self.assertIn(w, text)
        shell = (ROOT / "shell.qml").read_text()
        for fn in ("function offer(path: string)", "function add(path: string)", "function sendTo(peer: string)", "function state(): string"):
            self.assertIn(fn, shell)                               # what the script calls is there to be called

    def test_the_real_script_sends_several_files_as_one_sending(self):
        # the real scripts/raven-drive.sh against a stand-in `qs` that writes its calls down: the shell is never reached
        bin_dir = self.tmp / "bin"
        bin_dir.mkdir()
        log = self.tmp / "qs.log"
        (bin_dir / "qs").write_text('#!/bin/sh\nshift 2\n{ for a in "$@"; do printf "[%s] " "$a"; done; echo; } >> "$QS_LOG"\n'
                                    '[ "$4" = state ] && echo \'{"on":true}\'\nexit 0\n')
        (bin_dir / "qs").chmod(0o755)
        env = dict(os.environ, PATH=f"{bin_dir}:{os.environ['PATH']}", QS_LOG=str(log))
        comma = self.here / "one, two.txt"
        comma.write_text("x")
        r = subprocess.run(["sh", str(ROOT / "scripts/raven-drive.sh"), "send", "p-ada", str(self.here / "a.txt"), str(self.here / "folder"),
                            str(self.here / "b c.md"), str(comma), str(self.here / "missing")], env=env, capture_output=True, text=True, timeout=20)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.splitlines()[-1], "ok sent 4 to p-ada")
        self.assertIn(f"skipped {self.here}/missing: not a file or a folder", r.stdout)
        calls = [c.strip() for c in log.read_text().splitlines()]
        self.assertEqual(calls, [f"[ipc] [call] [raven] [add] [{self.here}/a.txt]", f"[ipc] [call] [raven] [add] [{self.here}/folder]",
                                 f"[ipc] [call] [raven] [add] [{self.here}/b c.md]",
                                 "[ipc] [call] [raven] [sendTo] [p-ada]",                      # the two gathered go as one sending
                                 f"[ipc] [call] [raven] [offer] [{comma}]", "[ipc] [call] [raven] [sendTo] [p-ada]"])   # a comma: alone, whole
        r = subprocess.run(["sh", str(ROOT / "scripts/raven-drive.sh"), "state"], env=env, capture_output=True, text=True, timeout=20)
        self.assertEqual(json.loads(r.stdout), {"on": True})
        (bin_dir / "qs").write_text("#!/bin/sh\nexit 1\n")          # a shell that does not answer: an empty answer, not an error
        r = subprocess.run(["sh", str(ROOT / "scripts/raven-drive.sh"), "state"], env=env, capture_output=True, text=True, timeout=20)
        self.assertEqual((r.returncode, r.stdout.strip()), (0, "{}"))


class MenuChoice(RavenPlaces):
    """The right-click menu is short by default and yours to change: a catalogue of its entries, each on or off, kept
    between runs; what is off waits under More and still runs."""

    test_the_computers_raven_sees_are_places = None            # the parent's tests are not run again here
    test_files_dropped_on_a_computer_are_sent_to_it_and_folders_are_not = None
    test_a_computer_opens_as_ravens_own_queue = None
    test_the_right_click_names_the_computers = None
    test_drops_on_folders_places_and_the_trash_are_queued_jobs = None
    test_the_real_script_asks_only_the_shell = None
    test_the_real_script_sends_several_files_as_one_sending = None

    def menu(self, *names, where=None, flags=(), **extra):
        return self.run_files(where or self.here, *flags, "--list-actions", *[self.here / n for n in names], **extra)

    def ids(self, part):
        return [a["id"] for a in part]

    def test_the_wallpaper_script_asks_the_shell_and_else_sets_it_itself(self):
        # scripts/index-wallpaper.sh in a root of its own, with stand-ins for `qs` and for wallpaper.sh: no real wallpaper is set
        import shutil
        root = self.tmp / "wallroot"
        (root / "scripts").mkdir(parents=True)
        shutil.copy(ROOT / "scripts/index-wallpaper.sh", root / "scripts/index-wallpaper.sh")
        self.assertEqual(subprocess.run(["sh", "-n", str(root / "scripts/index-wallpaper.sh")]).returncode, 0)
        log = self.tmp / "wall.log"
        (root / "scripts/wallpaper.sh").write_text(f'#!/bin/sh\necho "script $*" >> "{log}"\n')
        bin_dir = self.tmp / "wallbin"
        bin_dir.mkdir()
        (bin_dir / "qs").write_text(f'#!/bin/sh\necho "qs $*" >> "{log}"\nexit ${{QS_ANSWERS:-0}}\n')
        (bin_dir / "qs").chmod(0o755)
        pic = self.here / "a.txt"                                   # the script only hands a file over; what it is was INDEX's to judge

        def run(*args, **extra):
            env = dict(os.environ, PATH=f"{bin_dir}:{os.environ['PATH']}", **extra)
            return subprocess.run(["sh", str(root / "scripts/index-wallpaper.sh"), *map(str, args)], env=env, capture_output=True, text=True, timeout=20)

        r = run(pic)
        self.assertEqual((r.returncode, r.stdout.strip()), (0, "Wallpaper set: a.txt"))
        self.assertEqual(log.read_text().splitlines(), [f"qs -p {root} ipc call wall set {pic}"])      # the shell answered: it alone was asked
        log.unlink()
        r = run(pic, QS_ANSWERS="1")                                # no shell: the script the shell would have used
        self.assertEqual(r.returncode, 0)
        self.assertEqual(log.read_text().splitlines()[-1], f"script set {pic}")
        log.unlink()
        self.assertNotEqual(run(self.here / "missing.png").returncode, 0)
        self.assertNotEqual(run(self.here / "one, two.png").returncode, 0)
        self.assertFalse(log.exists())

    def test_remind_me_of_this_hands_the_file_and_the_time_to_its_script(self):
        log = self.tmp / "remind.log"
        (self.fake / "scripts/index-remind.sh").write_text(f'#!/bin/sh\n{{ for a in "$@"; do printf "[%s]" "$a"; done; echo; }} >> "{log}"\necho "On the checklist"\n')
        m = self.menu("a.txt")
        self.assertIn("remind", self.ids(m["more"]))                # there, but not in the short menu
        self.assertNotIn("remind", self.ids(m["actions"]))
        out = self.run_files(self.here, "--action", "remind", self.here / "a.txt", REVISH_FILES_ANSWER="tomorrow 9:00")
        self.assertTrue(out["ran"])
        self.assertEqual(out["state"]["status"], "On the checklist")
        out = self.run_files(self.here, "--action", "remind", self.here / "folder", REVISH_FILES_ANSWER="")
        self.assertEqual(log.read_text().splitlines(), [f"[{self.here}/a.txt][tomorrow 9:00]", f"[{self.here}/folder]"])   # nothing typed: no time handed on
        log.unlink()
        self.run_files(self.here, "--action", "remind", self.here / "a.txt")           # the question was closed: nothing is asked of the shell
        self.assertFalse(log.exists())

    def test_the_reminder_script_asks_the_shell_for_a_task_and_its_time(self):
        # scripts/index-remind.sh against a stand-in `qs` that writes its calls down and answers as the shell would
        self.assertEqual(subprocess.run(["sh", "-n", str(ROOT / "scripts/index-remind.sh")]).returncode, 0)
        bin_dir = self.tmp / "remindbin"
        bin_dir.mkdir()
        log = self.tmp / "qs.log"
        (bin_dir / "qs").write_text('#!/bin/sh\nshift 2\n{ for a in "$@"; do printf "[%s]" "$a"; done; echo; } >> "$QS_LOG"\n'
                                    '[ "${QS_DOWN:-}" = 1 ] && exit 1\n[ "$4" = taskAdd ] && echo \'"t1d"\'\nexit 0\n')
        (bin_dir / "qs").chmod(0o755)
        pic = self.here / "plan, final.txt"
        pic.write_text("x")
        today = subprocess.run(["date", "+%F"], capture_output=True, text=True).stdout.strip()
        tomorrow = subprocess.run(["date", "-d", "tomorrow", "+%F"], capture_output=True, text=True).stdout.strip()

        def run(*args, **extra):
            log.unlink(missing_ok=True)
            env = dict(os.environ, PATH=f"{bin_dir}:{os.environ['PATH']}", QS_LOG=str(log), **extra)
            r = subprocess.run(["sh", str(ROOT / "scripts/index-remind.sh"), *map(str, args)], env=env, capture_output=True, text=True, timeout=20)
            calls = [c[len("[ipc][call][action]"):] for c in log.read_text().splitlines()] if log.exists() else []
            return r.returncode, r.stdout.strip(), calls

        a = self.here / "a.txt"
        self.assertEqual(run(a), (0, "On STRATA's checklist: Look at a.txt", [f"[taskAdd][Look at a.txt][{today}]", f"[dutyFile][t1d][{a}]"]))
        rc, said, calls = run(a, "14:30")
        self.assertEqual((rc, calls), (0, [f"[taskAdd][Look at a.txt][{today}]", "[dutyAt][t1d][14:30]", f"[dutyFile][t1d][{a}]"]))
        self.assertIn("(14:30)", said)
        self.assertEqual(run(a, "+45")[2][1], "[dutyAt][t1d][+45]")
        self.assertEqual(run(a, "Tomorrow", "9:00")[2][:2], [f"[taskAdd][Look at a.txt][{tomorrow}]", "[dutyAt][t1d][9:00]"])
        self.assertEqual(run(a, "tomorrow")[2], [f"[taskAdd][Look at a.txt][{tomorrow}]", f"[dutyFile][t1d][{a}]"])
        self.assertEqual(run(pic)[2], [f"[taskAdd][Look at plan  final.txt][{today}]"])            # a comma: out of the words, and the path is not handed over
        for bad in ("soon", "25:00", "14:3", "+", "tomorrow noon", "14:30; rm -rf x"):
            rc, said, calls = run(a, bad)
            self.assertEqual((rc, calls), (2, []), bad)             # not a time: nothing is asked
        rc, said, calls = run(a, "14:30", QS_DOWN="1")
        self.assertEqual(rc, 1)
        self.assertIn("nothing was added", said)
        self.assertEqual(run(self.here / "missing")[0], 2)

    def test_the_menu_is_short_by_default_and_the_rest_waits_under_more(self):
        m = self.menu("folder")
        shown = self.ids(m["actions"])
        self.assertEqual(shown, ["open", "open-tab", "quick-look", "compress", "raven-to:p-ada", "raven-to:p-bob", "raven-send", "nox-send",
                                 "nox-summarise", "copy", "cut", "rename", "trash", "properties", "new-folder", "terminal"])
        more = self.ids(m["more"])
        for key in ("open-window", "pin", "change-icon", "invert-selection", "copy-path", "duplicate", "new-file", "template:=text"):
            self.assertIn(key, more)
        self.assertEqual(sorted(shown + more), sorted(self.ids(m["all"])))       # nothing is lost between the two
        on_a_file = self.ids(self.menu("a.txt")["actions"])
        self.assertTrue({"raven-to:p-ada", "locket-lock", "nox-rename", "open", "quick-look"} <= set(on_a_file))
        beside = self.ids(self.menu()["actions"])
        self.assertEqual(beside, ["new-folder", "terminal", "properties"])        # nothing copied: no Paste; the folder's own few
        copied = self.ids(self.menu(flags=("--copied", self.here / "a.txt"))["actions"])
        self.assertEqual(copied, ["paste", "new-folder", "terminal", "properties"])

    def test_an_entry_can_be_taken_out_and_put_back_and_the_choice_is_kept(self):
        m = self.menu("folder", flags=("--menu-off", "quick-look", "--menu-on", "duplicate"))
        self.assertNotIn("quick-look", self.ids(m["actions"]))
        self.assertIn("quick-look", self.ids(m["more"]))
        self.assertIn("duplicate", self.ids(m["actions"]))
        kept = json.loads((self.tmp / "config/revish/index.json").read_text())["menu"]
        self.assertEqual(kept, {"quick-look": False, "duplicate": True})         # only what differs from the default
        m = self.menu("folder")                                                 # the next window: the same menu
        self.assertNotIn("quick-look", self.ids(m["actions"]))
        self.assertIn("duplicate", self.ids(m["actions"]))
        state, calls = self.do("quick-look", "a.txt")                           # switched off, it still runs
        self.assertEqual(calls[-1], f"quicklook [{self.here}/a.txt]")
        m = self.menu("folder", flags=("--menu-on", "quick-look"))              # ticked again: back to the default, nothing kept for it
        self.assertIn("quick-look", self.ids(m["actions"]))
        self.assertEqual(json.loads((self.tmp / "config/revish/index.json").read_text())["menu"], {"duplicate": True})
        m = self.menu("folder", flags=("--menu-default",))
        self.assertNotIn("duplicate", self.ids(m["actions"]))
        self.assertNotIn("menu", json.loads((self.tmp / "config/revish/index.json").read_text()))

    def test_the_window_can_go_while_a_script_is_still_answering(self):
        # RAVEN is asked when the window comes up; a run that ends at once closes the window under that answer
        slow = self.fake / "scripts/raven-drive.sh"
        slow.write_text(RAVEN_DRIVE.replace('state) cat "$RAVEN_STATE_FILE" ;;', 'state) sleep 0.3; cat "$RAVEN_STATE_FILE" ;;'))
        for _ in range(12):
            self.run_files("--menu-entries")                       # used to end in a crash now and then

    def test_a_pair_and_a_family_of_entries_go_by_one_key(self):
        m = self.menu("folder", flags=("--menu-on", "pin", "--menu-off", "nox-send"))
        self.assertIn("pin", self.ids(m["actions"]))
        self.assertNotIn("nox-send", self.ids(m["actions"]))
        self.assertIn("nox-summarise", self.ids(m["actions"]))                  # its neighbours are their own entries
        self.do("pin", "folder")
        m = self.menu("folder")
        self.assertIn("unpin", self.ids(m["actions"]))                          # Pin and Unpin are one entry
        m = self.menu("a.txt", flags=("--menu-off", "raven-to"))
        self.assertFalse([i for i in self.ids(m["actions"]) if i.startswith("raven-to:")])
        self.assertEqual(sorted(i for i in self.ids(m["more"]) if i.startswith("raven-to:")), ["raven-to:p-ada", "raven-to:p-bob"])

    def test_the_settings_list_is_the_list_the_menu_can_build(self):
        entries = self.run_files("--menu-entries")
        keys = [e["key"] for e in entries]
        self.assertEqual(len(keys), len(set(keys)))
        self.assertTrue(all(e["group"] and e["label"] for e in entries))
        on = sorted(e["key"] for e in entries if e["default"])
        self.assertEqual(on, sorted(["open", "open-tab", "quick-look", "open-with", "show-in-folder", "wallpaper", "archive-open", "extract", "compress", "raven-send",
                                     "raven-to", "locket-lock", "locket-lock-for", "locket-lock-password", "locket-unlock", "locket-sign", "locket-verify",
                                     "locket-key", "nox-send", "nox-summarise", "nox-rename", "drive-share", "drive-stop", "cut", "copy", "paste", "rename", "rename-many", "trash", "undo",
                                     "properties", "new-folder", "terminal", "siphon", "copy-to-other", "move-to-other", "restore", "delete", "empty-trash", "forget",
                                     "raven-paste", "queue-run", "queue-drop"]))
        # every key the action table can produce, over the situations there are, is in the catalogue, and the other way round
        seen = set()

        def take(m):
            seen.update(a["key"] for a in m["all"])

        other = self.tmp / "other"
        other.mkdir()
        (other / "x.txt").write_text("x")
        take(self.menu("a.txt"))
        take(self.menu("a.txt", "b c.md"))
        take(self.menu("folder", flags=("--copied", self.here / "a.txt")))
        take(self.menu("sealed.gpg"))
        take(self.menu("pack1.tar.gz"))
        (self.fake / "scripts/index-wallpaper.sh").write_text("#!/bin/sh\n")
        (self.fake / "scripts/index-remind.sh").write_text("#!/bin/sh\n")
        from PIL import Image
        Image.new("RGB", (64, 48), (9, 9, 9)).save(self.here / "pic.png")
        take(self.menu("pic.png"))
        take(self.menu("a.txt", NO_KEY="1"))
        take(self.menu(flags=("--copied", self.here / "a.txt")))
        take(self.menu("a.txt", flags=("--split", other)))
        take(self.run_files(self.here, "--action", "trash", self.here / "b c.md"))  if False else None
        self.do("trash", "b c.md")
        take(self.run_files("trash:///", "--list-actions", self.tmp / "data/Trash/files/b c.md"))
        take(self.run_files("trash:///", "--list-actions"))
        self.do("open", "a.txt")
        take(self.run_files("recent:///", "--list-actions", self.here / "a.txt"))
        take(self.run_files("raven://p-ada", "--list-actions"))
        take(self.run_files(self.here, "--hold", "--drop-on", "", other / "x.txt", "--list-actions"))        # something waiting in the queue
        take(self.run_files(self.here, "--drop-on", "", other / "x.txt", "--list-actions"))                  # something to undo
        take(self.run_files(self.here, "--action", "new-tab", "--then", "select-all")["state"] and self.menu())
        take(self.run_files(self.here, "--action", "pin-here") and self.menu("folder"))
        drive = self.tmp / "drive.json"                             # RAVEN's drive, with "folder" on it
        drive.write_text(json.dumps({"running": True, "devices": [{"id": "L", "name": "laptop", "connected": True}], "offers": [], "asking": [],
                                     "folders": [{"id": "f", "label": "folder", "path": str(self.here / "folder"), "devices": []}]}))
        (self.fake / "scripts/raven-sync.sh").write_text(f'#!/bin/sh\ncat "{drive}"\n')
        # siphon: only with a link on the clipboard, and this process has no clipboard of its own to put one on
        take(self.menu("folder"))
        missing = set(keys) - seen - {"archive-open", "compress-program", "close-tab", "open-with", "always-with", "template", "siphon"}
        self.assertEqual(missing, set(), "in the settings, but no situation here builds it")
        self.assertEqual(seen - set(keys), set(), "the menu can build it, but the settings do not list it")
