import json
import os
import select
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / "bin/zaiacfs"
FISH_CLI = ROOT / "scripts/zaiac.fish"


def ensure_built():
    if not BIN.is_file() or not os.access(BIN, os.X_OK):
        subprocess.run(["sh", str(ROOT / "scripts/build-fs.sh"), "--if-stale"], check=True)


def can_mount_fuse():
    return Path("/dev/fuse").exists() and (shutil.which("fusermount3") or shutil.which("fusermount"))


def read_event(proc, timeout=5.0):
    """The daemon's next line. Read from the pipe itself, with what is left over kept for the next call: two events
    written at once are two answers, not one and a silence."""
    left = getattr(proc, "_left", b"")
    deadline = time.monotonic() + timeout
    while True:
        while b"\n" in left:
            line, left = left.split(b"\n", 1)
            if line.strip():
                proc._left = left
                return json.loads(line)
        rem = deadline - time.monotonic()
        if rem <= 0:
            break
        r, _, _ = select.select([proc.stdout], [], [], max(0.05, rem))
        if r:
            chunk = os.read(proc.stdout.fileno(), 65536)
            if not chunk:
                break
            left += chunk
    proc._left = left
    return None


class PlumberUnitTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        ensure_built()

    def plumb(self, *args, stdin_text=None):
        r = subprocess.run(
            [str(BIN), "plumb", "--dry-run", *args],
            input=stdin_text,
            capture_output=True,
            text=True,
            check=True,
        )
        return [json.loads(l) for l in r.stdout.splitlines() if l.strip()]

    def test_file_kinds_and_verbs(self):
        self.assertEqual(self.plumb("/tmp/secret.gpg")[0]["action"], "locket:unlock")
        self.assertEqual(self.plumb("/tmp/doc.sig")[0]["action"], "locket:verify")
        self.assertEqual(self.plumb("/tmp/notes.md")[0]["action"], "quicklook:open")
        self.assertEqual(self.plumb("--verb", "lock", "/tmp/notes.md")[0]["action"], "locket:lock")
        self.assertEqual(self.plumb("--verb", "nox", "/tmp/notes.md")[0]["action"], "nox:attach")
        res = self.plumb("--verb", "send", "--extra", "thinkpad", "/tmp/notes.md")[0]
        self.assertEqual(res["action"], "raven:send")
        self.assertEqual(res["extra"], "thinkpad")

    def test_urls_windows_hosts_and_text(self):
        self.assertEqual(self.plumb("https://example.org")[0]["action"], "open:url")
        self.assertEqual(self.plumb("--verb", "download", "https://example.org/a.iso")[0]["action"], "download:add")
        self.assertEqual(self.plumb("win:2")[0]["action"], "win:focus")
        self.assertEqual(self.plumb("--verb", "nox", "win:2")[0]["action"], "nox:window")
        self.assertEqual(self.plumb("host:1.2.3.4")[0]["action"], "sonar:inspect")
        self.assertEqual(self.plumb("--verb", "block", "1.2.3.4")[0]["action"], "sonar:stage")
        self.assertEqual(self.plumb("--verb", "nox", "why is wayfire slow?")[0]["action"], "nox:ask")

    def test_chained_pipeline(self):
        stages = self.plumb("lock | send:thinkpad | /tmp/report.pdf")
        self.assertEqual(len(stages), 2)
        self.assertEqual(stages[0]["action"], "locket:lock")
        self.assertEqual(stages[0]["target"], "/tmp/report.pdf")
        self.assertEqual(stages[1]["action"], "raven:send")
        self.assertEqual(stages[1]["extra"], "thinkpad")
        self.assertEqual(stages[1]["target"], "/tmp/report.pdf")

    def test_custom_rules_file(self):
        with tempfile.TemporaryDirectory() as td:
            rules = Path(td) / "plumbing.rules"
            rules.write_text("kind=file match=\\.custom$ verb=default -> nox:attach\n")
            res = self.plumb("--rules", str(rules), "/tmp/foo.custom")[0]
            self.assertTrue(res["matched"])
            self.assertEqual(res["action"], "nox:attach")

    def test_namespace_list_and_dry_run(self):
        r = subprocess.run([str(BIN), "ns", "list"], capture_output=True, text=True, check=True)
        for name in ("full", "work", "nox", "minimal", "airgap"):
            self.assertIn(name + "\t", r.stdout)
        dry = subprocess.run(
            [str(BIN), "ns", "run", "--mount", "/tmp/fake-zaiac", "--profile", "airgap", "--dry-run", "--", "true"],
            capture_output=True,
            text=True,
            check=True,
        )
        self.assertIn("--unshare-net", dry.stdout)
        self.assertIn("--tmpfs /zaiac", dry.stdout)
        self.assertIn("--tmpfs /tmp/fake-zaiac", dry.stdout)

    def test_fish_cli_and_completions_syntax(self):
        if not shutil.which("fish"):
            self.skipTest("fish not installed")
        subprocess.run(
            [
                "fish",
                "-n",
                str(FISH_CLI),
                str(ROOT / "integrations/fish/completions/zaiac.fish"),
                str(ROOT / "integrations/fish/conf.d/zaiac.fish"),
            ],
            check=True,
        )


@unittest.skipUnless(can_mount_fuse(), "needs /dev/fuse and fusermount3")
class LiveFuseAndNamespacesTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        ensure_built()

    def setUp(self):
        self.more = []
        self.td = tempfile.TemporaryDirectory()
        self.base = Path(self.td.name)
        self.mnt = self.base / "mnt"
        self.drop = self.base / "drop"
        self.rules = self.base / "plumbing.rules"
        self.proc = subprocess.Popen(
            [
                str(BIN),
                "serve",
                "--mount",
                str(self.mnt),
                "--drop-dir",
                str(self.drop),
                "--rules",
                str(self.rules),
                "--exit-on-eof",
            ],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        ev = read_event(self.proc, timeout=5.0)
        if not ev or ev.get("ev") != "ready":
            err = self.proc.stderr.read() if self.proc.poll() is not None else ""
            self.proc.kill()
            if "Operation not permitted" in err or "Permission denied" in err or "fuse_mount" in err:
                self.skipTest(f"FUSE mount blocked in this environment: {err.strip()}")
            self.fail(f"zaiacfs did not become ready: ev={ev} stderr={err}")

        # Seed rich desktop state over stdin
        state = {
            "cmd": "state",
            "preset": "ATTACHE",
            "workspace": 2,
            "desktopMd": "# Desktop\nWorkspace 2\n- [1] alacritty: fish",
            "windows": [
                {"id": "1", "app": "alacritty", "title": "fish — zaiac", "pid": 4242, "ws": 2, "geom": "0 0 1200 800", "cpu": 1.5, "focused": True},
                {"id": "2", "app": "firefox", "title": "Plan 9", "pid": 4343, "ws": 1, "geom": "10 10 900 700", "cpu": 12.3, "focused": False},
            ],
            "clip": {"now": "hello-clip", "history": "1\thello-clip\n2\told-clip"},
            "media": {"now": "Boards of Canada — Roygbiv [playing]"},
            "alerts": {"active": "", "history": "Screenshot\tSaved"},
            "sonar": {"hosts": "firefox\t93.184.216.34\texample.com", "listen": "22/tcp\tsshd\tok", "firewall": "present=1 active=1"},
            "peers": [{"id": "peer-tp", "name": "ThinkPad", "addr": "192.168.1.44", "fp": "AA:BB", "known": True}],
            "nox": {"state": "connected=1 busy=0 mode=code to=local"},
            "locket": {"entries": "GitHub\tgithub.com\tre-v0", "keys": "gpg\tDEADBEEF\tre-v0"},
            "strata": {"today": "alacritty\t45m", "note": "Built zaiacfs."},
            "panels": [{"key": "notes", "label": "SCRIBE", "glyph": "\U000f03eb", "hint": "notes", "open": True},
                       {"key": "net", "label": "SONAR", "glyph": "\U000f0437", "hint": "network", "open": False}],
            "pins": [{"id": "firefox", "name": "Firefox"}, {"id": "org.kde.dolphin", "name": "Dolphin"}, {"id": "alacritty", "name": ""}],
            "tasks": [{"id": "m3x9k2", "text": "Buy milk", "day": "2026-12-10", "at": "14:30", "habit": False},
                      {"id": "h1", "text": "Water the plants", "day": "", "at": "", "habit": True},
                      {"id": "x/../y", "text": "../../etc/passwd", "day": "", "at": "", "habit": False}],
        }
        self.proc.stdin.write(json.dumps(state) + "\n")
        self.proc.stdin.flush()
        time.sleep(0.05)

    def tearDown(self):
        try:
            if self.proc.poll() is None:
                self.proc.stdin.write('{"cmd":"quit"}\n')
                self.proc.stdin.flush()
                self.proc.wait(timeout=3)
        except Exception:
            self.proc.kill()
            self.proc.wait(timeout=3)
        for s in (self.proc.stdin, self.proc.stdout, self.proc.stderr):
            try:
                if s:
                    s.close()
            except Exception:
                pass
        subprocess.run(["fusermount3", "-uz", str(self.mnt)], stderr=subprocess.DEVNULL)
        for proc, mount in self.more:
            if proc.poll() is None:
                proc.kill()
            proc.wait(timeout=3)
            for f in (proc.stdin, proc.stdout, proc.stderr):
                try:
                    f.close()
                except Exception:
                    pass
            subprocess.run(["fusermount3", "-uz", str(mount)], stderr=subprocess.DEVNULL)
        self.td.cleanup()

    def test_reads_symlinks_and_readonly_guards(self):
        self.assertIn("ATTACHE", (self.mnt / "README").read_text())
        self.assertEqual((self.mnt / "preset").read_text().strip(), "ATTACHE")
        self.assertEqual((self.mnt / "workspace").read_text().strip(), "2")
        self.assertIn("Workspace 2", (self.mnt / "desktop.md").read_text())
        self.assertEqual(os.readlink(self.mnt / "win/current"), "1")
        self.assertEqual((self.mnt / "win/current/app").read_text().strip(), "alacritty")
        self.assertEqual((self.mnt / "win/2/title").read_text().strip(), "Plan 9")
        self.assertEqual((self.mnt / "clip/now").read_text(), "hello-clip")
        self.assertIn("Roygbiv", (self.mnt / "media/now").read_text())
        self.assertIn("example.com", (self.mnt / "sonar/hosts").read_text())
        self.assertIn("thinkpad\tThinkPad", (self.mnt / "peers/index").read_text())
        self.assertIn("GitHub", (self.mnt / "locket/entries").read_text())
        self.assertIn("nox\t", (self.mnt / "ns/index").read_text())

        with self.assertRaises(PermissionError):
            (self.mnt / "desktop.md").write_text("tamper")
        with self.assertRaises(PermissionError):
            (self.mnt / "locket/entries").write_text("tamper")

    def test_control_writes_plumber_and_raven_dropbox(self):
        (self.mnt / "preset").write_text("VESPER\n")
        ev = read_event(self.proc)
        self.assertEqual(ev, {"ev": "preset", "name": "VESPER"})
        self.assertEqual((self.mnt / "preset").read_text().strip(), "VESPER")

        (self.mnt / "win/current/ctl").write_text("focus\n")
        ev = read_event(self.proc)
        self.assertEqual(ev, {"ev": "win", "id": "1", "cmd": "focus"})

        (self.mnt / "plumb").write_text("lock | send:thinkpad | /tmp/report.pdf\n")
        ev1 = read_event(self.proc)
        ev2 = read_event(self.proc)
        self.assertEqual(ev1["action"], "locket:lock")
        self.assertEqual(ev2["action"], "raven:send")
        self.assertEqual(ev2["extra"], "thinkpad")
        log = (self.mnt / "plumb.log").read_text()
        self.assertIn("locket:lock", log)
        self.assertIn("raven:send", log)

        # RAVEN dropbox: copying a file into /peers/thinkpad/drop/ stages it and emits raven_send!
        drop_file = self.mnt / "peers/thinkpad/drop/hello.txt"
        drop_file.write_bytes(b"plan9-over-lan")
        ev = read_event(self.proc)
        self.assertEqual(ev["ev"], "raven_send")
        self.assertEqual(ev["peer"], "peer-tp")
        self.assertEqual(ev["name"], "hello.txt")
        self.assertEqual(Path(ev["path"]).read_bytes(), b"plan9-over-lan")

        # Live plumb.rules hot reload
        (self.mnt / "plumb.rules").write_text("kind=text match=^magic: verb=default -> alerts:notify\n")
        ev = read_event(self.proc)
        self.assertEqual(ev["ev"], "plumb_rules_reloaded")
        (self.mnt / "plumb").write_text("magic:hello\n")
        ev = read_event(self.proc)
        self.assertEqual(ev["action"], "alerts:notify")

    def state(self, **parts):
        self.proc.stdin.write(json.dumps(dict(cmd="state", **parts)) + "\n")
        self.proc.stdin.flush()
        time.sleep(0.05)

    def test_panels_are_files_and_a_write_opens_one(self):
        self.assertEqual((self.mnt / "panels/index").read_text(), "notes\topen\tSCRIBE\tnotes\nnet\tclosed\tSONAR\tnetwork\n")
        self.assertEqual(sorted(os.listdir(self.mnt / "panels")), ["index", "net", "notes"])
        self.assertEqual(sorted(os.listdir(self.mnt / "panels/net")), ["ctl", "glyph", "hint", "label", "state"])
        self.assertEqual((self.mnt / "panels/notes/label").read_text(), "SCRIBE\n")
        self.assertEqual((self.mnt / "panels/notes/glyph").read_text(), "\U000f03eb\n")
        self.assertEqual((self.mnt / "panels/net/state").read_text(), "closed\n")
        (self.mnt / "panels/net/ctl").write_text("open\n")
        self.assertEqual(read_event(self.proc), {"ev": "panel", "key": "net", "cmd": "open"})
        self.assertEqual((self.mnt / "panels/net/state").read_text(), "open\n")           # said at once
        (self.mnt / "panels/notes/ctl").write_text("Toggle")
        self.assertEqual(read_event(self.proc), {"ev": "panel", "key": "notes", "cmd": "toggle"})
        (self.mnt / "panels/net/ctl").write_text("explode\n")                             # not a thing a panel does: nothing is sent
        (self.mnt / "ctl").write_text("lock\n")
        self.assertEqual(read_event(self.proc), {"ev": "ctl", "line": "lock"})
        with self.assertRaises(PermissionError):
            (self.mnt / "panels/net/state").write_text("open")
        with self.assertRaises(FileNotFoundError):
            (self.mnt / "panels/nothing/ctl").write_text("open")
        self.state(panels=[{"key": "net", "label": "SONAR", "glyph": "", "hint": "network", "open": False}])   # the shell's word holds
        self.assertEqual((self.mnt / "panels/index").read_text(), "net\tclosed\tSONAR\tnetwork\n")

    def test_pins_are_files_removed_to_unpin_and_touched_to_pin(self):
        self.assertEqual((self.mnt / "pins/index").read_text(), "1\tfirefox\tFirefox\n2\torg.kde.dolphin\tDolphin\n3\talacritty\t\n")
        self.assertEqual(sorted(os.listdir(self.mnt / "pins")), ["alacritty", "ctl", "firefox", "index", "org.kde.dolphin"])
        self.assertEqual((self.mnt / "pins/firefox").read_text(), "Firefox\n")
        self.assertEqual((self.mnt / "pins/alacritty").read_text(), "alacritty\n")        # no name known: its id
        os.remove(self.mnt / "pins/firefox")
        self.assertEqual(read_event(self.proc), {"ev": "pin", "cmd": "remove", "id": "firefox"})
        self.assertNotIn("firefox", os.listdir(self.mnt / "pins"))
        (self.mnt / "pins/org.gimp.GIMP").touch()
        self.assertEqual(read_event(self.proc), {"ev": "pin", "cmd": "add", "id": "org.gimp.GIMP"})
        self.assertIn("org.gimp.GIMP", os.listdir(self.mnt / "pins"))
        (self.mnt / "pins/org.gimp.GIMP").touch()                                         # already pinned: nothing more is asked
        (self.mnt / "pins/ctl").write_text("move alacritty -1\nmove alacritty 7\nremove org.kde.dolphin\nfly away\n")
        self.assertEqual(read_event(self.proc), {"ev": "pin", "cmd": "move", "id": "alacritty", "by": -1})
        self.assertEqual(read_event(self.proc), {"ev": "pin", "cmd": "remove", "id": "org.kde.dolphin"})
        for never in ("index", "ctl"):
            with self.assertRaises(PermissionError):
                os.remove(self.mnt / "pins" / never)
        with self.assertRaises(FileNotFoundError):
            os.remove(self.mnt / "pins/not-pinned")
        self.assertIsNone(read_event(self.proc, timeout=0.3))                             # and nothing else was said

    def test_tasks_are_files_removed_to_tick_and_a_line_adds_one(self):
        names = sorted(os.listdir(self.mnt / "tasks"))
        # a task whose words and id would climb out of the folder is a plain file's name like any other
        self.assertEqual(names, ["buy-milk.m3x9k2", "etcpasswd.x..y", "index", "new", "water-the-plants.h1"])
        os.remove(self.mnt / "tasks/etcpasswd.x..y")
        self.assertEqual(read_event(self.proc), {"ev": "task", "cmd": "done", "id": "x/../y"})   # ticked by its real id
        self.assertEqual((self.mnt / "tasks/buy-milk.m3x9k2").read_text(), "Buy milk 14:30\n")
        self.assertEqual((self.mnt / "tasks/index").read_text(),
                         "buy-milk.m3x9k2\ttask\t2026-12-10\t14:30\tBuy milk\nwater-the-plants.h1\thabit\t-\t-\tWater the plants\n")
        os.remove(self.mnt / "tasks/buy-milk.m3x9k2")
        self.assertEqual(read_event(self.proc), {"ev": "task", "cmd": "done", "id": "m3x9k2"})
        self.assertEqual(sorted(os.listdir(self.mnt / "tasks")), ["index", "new", "water-the-plants.h1"])
        (self.mnt / "tasks/new").write_text("call the bank 9:15\n\n  feed the cat  \n")
        self.assertEqual(read_event(self.proc), {"ev": "task", "cmd": "add", "text": "call the bank 9:15"})
        self.assertEqual(read_event(self.proc), {"ev": "task", "cmd": "add", "text": "feed the cat"})
        with self.assertRaises(PermissionError):
            os.remove(self.mnt / "tasks/index")
        with self.assertRaises(PermissionError):
            (self.mnt / "tasks/water-the-plants.h1").write_text("changed")
        # the same task keeps its file while others come and go
        self.state(tasks=[{"id": "zz", "text": "Water the plants", "day": "", "at": "", "habit": False},
                          {"id": "h1", "text": "Water the plants", "day": "", "at": "", "habit": True}])
        self.assertEqual(sorted(os.listdir(self.mnt / "tasks")), ["index", "new", "water-the-plants.h1", "water-the-plants.zz"])

    def test_a_window_keeps_its_path_while_others_open_and_close(self):
        # the ids are the shell's to give (services/ZaiacFs.qml gives each window one for as long as it lives); here:
        # whatever ids come, a path is that window's and nobody else's, in any order, and `current` follows the focus
        self.state(windows=[{"id": "7", "app": "mpv", "title": "film", "focused": False},
                            {"id": "2", "app": "firefox", "title": "Plan 9", "focused": True}])
        self.assertEqual(sorted(os.listdir(self.mnt / "win")), ["2", "7", "current", "index"])
        self.assertEqual((self.mnt / "win/2/app").read_text(), "firefox\n")
        self.assertEqual((self.mnt / "win/7/app").read_text(), "mpv\n")
        self.assertEqual(os.readlink(self.mnt / "win/current"), "2")
        with self.assertRaises(FileNotFoundError):
            (self.mnt / "win/1/app").read_text()                                          # closed: its path is gone, not handed to another
        (self.mnt / "win/7/ctl").write_text("close\n")
        self.assertEqual(read_event(self.proc), {"ev": "win", "id": "7", "cmd": "close"})
        self.state(windows=[])
        self.assertEqual(sorted(os.listdir(self.mnt / "win")), ["index"])                  # nothing focused: no `current` left dangling

    def test_fish_cli_against_live_mount(self):
        if not shutil.which("fish"):
            self.skipTest("fish not installed")
        env = dict(os.environ, ZAIAC_FS=str(self.mnt))
        r = subprocess.run([str(FISH_CLI), "preset"], env=env, capture_output=True, text=True, check=True)
        self.assertEqual(r.stdout.strip(), "ATTACHE")
        r = subprocess.run([str(FISH_CLI), "win", "list"], env=env, capture_output=True, text=True, check=True)
        self.assertIn("alacritty", r.stdout)

    def serve(self, mount, *more):
        proc = subprocess.Popen([str(BIN), "serve", "--mount", str(mount), "--drop-dir", str(self.drop), "--rules", str(self.rules), "--exit-on-eof", *more],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        self.more.append((proc, mount))                             # ended and unmounted in tearDown, before the folder is removed
        return proc

    def test_a_daemon_that_died_is_replaced_on_the_same_mount(self):
        self.assertEqual((self.mnt / "pins/firefox").read_text(), "Firefox\n")
        self.proc.kill()                                            # as a crash: nothing is unmounted behind it
        self.proc.wait(timeout=3)
        with self.assertRaises(OSError):
            os.listdir(self.mnt)                                    # the mount point is dead
        again = self.serve(self.mnt)
        self.assertEqual(read_event(again), {"ev": "ready", "mount": str(self.mnt)})     # it cleared the dead one itself
        self.assertEqual(os.listdir(self.mnt / "pins"), ["index", "ctl"])                # alive, and empty until the shell says what there is
        again.stdin.write(json.dumps({"cmd": "state", "windows": [{"id": "7", "app": "mpv", "title": "film", "focused": True}],
                                      "pins": [{"id": "firefox", "name": "Firefox"}]}) + "\n")
        again.stdin.flush()
        time.sleep(0.05)
        self.assertEqual((self.mnt / "win/7/app").read_text(), "mpv\n")                  # the window is under the number it had
        (self.mnt / "win/7/ctl").write_text("focus\n")
        self.assertEqual(read_event(again), {"ev": "win", "id": "7", "cmd": "focus"})

    def test_a_mount_path_of_your_own_with_spaces_and_letters_of_any_kind(self):
        odd = self.base / "mój pulpit" / "za ż ółć"
        proc = self.serve(odd, "--state", str(self.base / "state.json")) if (self.base / "state.json").write_text(
            json.dumps({"preset": "VESPER", "panels": [{"key": "notes", "label": "SCRIBE", "glyph": "", "hint": "notes", "open": False}]})) else None
        self.assertEqual(read_event(proc), {"ev": "ready", "mount": str(odd)})
        self.assertEqual((odd / "preset").read_text(), "VESPER\n")                       # the state it was started with
        (odd / "panels/notes/ctl").write_text("open\n")
        self.assertEqual(read_event(proc), {"ev": "panel", "key": "notes", "cmd": "open"})
        rc, out, err = self.cli("panel", mount=odd)
        self.assertEqual((rc, out), (0, "notes\topen\tSCRIBE\tnotes\n"))
        self.assertIn(str(odd), (odd / "README").read_text())
        proc.stdin.close()                                          # its input ends: it goes, and takes its mount with it
        self.assertEqual(proc.wait(timeout=5), 0)
        self.assertEqual(os.listdir(odd), [])

    def test_the_daemon_refuses_what_it_does_not_know(self):
        r = subprocess.run([str(BIN), "serve", "--mount", str(self.base / "x"), "--frobnicate"], capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 2)
        self.assertIn("unknown option '--frobnicate'", r.stderr)
        self.assertFalse((self.base / "x").exists())                # and made nothing
        r = subprocess.run([str(BIN), "frobnicate"], capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 2)
        self.assertIn("unknown command", r.stderr)
        r = subprocess.run([str(BIN), "serve", "--mount", "/proc/nowhere/zaiac"], capture_output=True, text=True, timeout=10, stdin=subprocess.DEVNULL)
        self.assertNotEqual(r.returncode, 0)                        # a place that cannot be mounted on: said, and ended
        self.assertIn("zaiacfs:", r.stderr)

    def cli(self, *args, mount=None):
        env = dict(os.environ, ZAIAC_FS=str(mount or self.mnt))
        r = subprocess.run([str(FISH_CLI), *args], env=env, capture_output=True, text=True, timeout=20)
        return r.returncode, r.stdout, r.stderr

    def test_fish_cli_panels_pins_and_tasks_do_what_the_files_do(self):
        if not shutil.which("fish"):
            self.skipTest("fish not installed")
        self.assertEqual(self.cli("panel")[1], "notes\topen\tSCRIBE\tnotes\nnet\tclosed\tSONAR\tnetwork\n")
        self.assertEqual(self.cli("panel", "open", "net")[0], 0)
        self.assertEqual(read_event(self.proc), {"ev": "panel", "key": "net", "cmd": "open"})
        self.assertIn("firefox\tFirefox", self.cli("pins")[1])
        self.assertEqual(self.cli("pins", "remove", "firefox")[0], 0)
        self.assertEqual(read_event(self.proc), {"ev": "pin", "cmd": "remove", "id": "firefox"})
        self.assertEqual(self.cli("pins", "add", "org.gimp.GIMP")[0], 0)
        self.assertEqual(read_event(self.proc), {"ev": "pin", "cmd": "add", "id": "org.gimp.GIMP"})
        self.assertEqual(self.cli("pins", "move", "alacritty", "up")[0], 0)
        self.assertEqual(read_event(self.proc), {"ev": "pin", "cmd": "move", "id": "alacritty", "by": -1})
        self.assertIn("Buy milk", self.cli("task")[1])
        self.assertEqual(self.cli("task", "add", "call", "the", "bank", "9:15")[0], 0)
        self.assertEqual(read_event(self.proc), {"ev": "task", "cmd": "add", "text": "call the bank 9:15"})
        self.assertEqual(self.cli("task", "done", "buy-milk")[0], 0)                       # by the start of its name
        self.assertEqual(read_event(self.proc), {"ev": "task", "cmd": "done", "id": "m3x9k2"})

    def test_fish_cli_says_what_is_wrong_and_does_nothing(self):
        if not shutil.which("fish"):
            self.skipTest("fish not installed")
        wrong = [(("panel", "open", "nothing"), 1, "no panel 'nothing'"), (("panel", "explode", "net"), 2, "usage: zaiac panel"),
                 (("panel", "open"), 2, "usage: zaiac panel"), (("pins", "remove", "not-pinned"), 1, "is not pinned"),
                 (("pins", "move", "firefox", "sideways"), 2, "usage: zaiac pins move"), (("pins", "add", "../../etc"), 2, "not an application's id"),
                 (("pins", "remove", "index"), 2, "not an application's id"), (("task", "done", "no-such"), 1, "no open task"),
                 (("task", "done"), 2, "usage: zaiac task done"), (("task", "add"), 2, "usage: zaiac task add"),
                 (("win", "focus", "99"), 1, "no window '99'"), (("cat",), 2, "usage: zaiac cat"), (("send", "nobody", "/etc/hostname"), 1, "is not online"),
                 (("frobnicate",), 2, "unknown subcommand")]
        for args, code, said in wrong:
            rc, out, err = self.cli(*args)
            self.assertEqual((rc, out), (code, ""), args)
            self.assertIn(said, err, args)
        self.state(tasks=[{"id": "a1", "text": "Water the plants", "day": "", "at": "", "habit": False},
                          {"id": "b2", "text": "Water the garden", "day": "", "at": "", "habit": False}])
        rc, out, err = self.cli("task", "done", "water-the")
        self.assertEqual(rc, 1)
        self.assertIn("the start of several", err)
        self.assertIsNone(read_event(self.proc, timeout=0.4))                             # none of it reached the desktop

    def test_linux_namespaces_filter_zaiac_tree(self):
        if not shutil.which("bwrap"):
            self.skipTest("bubblewrap not installed")
        # Run inside `nox` namespace: /zaiac/desktop.md & /zaiac/win/1/app exist; /zaiac/locket, /zaiac/clip, /zaiac/ctl do NOT;
        # and the unfiltered host mountpoint is masked!
        script = (
            'test -r /zaiac/desktop.md && '
            'test "$(cat /zaiac/win/1/app)" = "alacritty" && '
            'test ! -e /zaiac/locket && '
            'test ! -e /zaiac/clip && '
            'test ! -e /zaiac/ctl && '
            f'test ! -e "{self.mnt}/locket" && '
            'echo "$ZAIAC_NS:$ZAIAC_FS"'
        )
        r = subprocess.run(
            [str(BIN), "ns", "run", "--mount", str(self.mnt), "--profile", "nox", "--", "sh", "-c", script],
            capture_output=True,
            text=True,
        )
        if r.returncode != 0 and ("setting up uid map" in r.stderr or "No permissions to create new namespace" in r.stderr):
            self.skipTest(f"unprivileged user namespaces disabled: {r.stderr.strip()}")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(r.stdout.strip(), "nox:/zaiac")

        # Run inside `minimal` namespace with --work <proj>: /work exists and /zaiac/preset is read-only!
        proj = self.base / "proj"
        proj.mkdir()
        (proj / "hello.txt").write_text("from-work")
        r2 = subprocess.run(
            [
                str(BIN), "ns", "run", "--mount", str(self.mnt), "--profile", "minimal",
                "--work", str(proj), "--", "sh", "-c",
                'test "$(pwd)" = "/work" && test "$(cat /work/hello.txt)" = "from-work" && ! (echo HACK > /zaiac/preset 2>/dev/null)'
            ],
            capture_output=True,
            text=True,
        )
        self.assertEqual(r2.returncode, 0, r2.stdout + r2.stderr)

        # Run inside `airgap` namespace (--unshare-net): only loopback exists in /sys/class/net or `ip`/proc net!
        r3 = subprocess.run(
            [
                str(BIN), "ns", "run", "--mount", str(self.mnt), "--profile", "airgap", "--",
                "sh", "-c", 'test "$ZAIAC_NS" = "airgap" && test -r /zaiac/desktop.md && test ! -e /zaiac/locket'
            ],
            capture_output=True,
            text=True,
        )
        self.assertEqual(r3.returncode, 0, r3.stdout + r3.stderr)


if __name__ == "__main__":
    unittest.main()
