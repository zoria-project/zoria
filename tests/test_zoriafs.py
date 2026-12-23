import errno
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
BIN = ROOT / "bin/zoriafs"
FISH_CLI = ROOT / "scripts/zoria.fish"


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
        self.assertEqual(self.plumb("--verb", "edit", "/tmp/notes.md")[0]["action"], "weles:open")
        loc = self.plumb("/tmp/notes.md:42:7")[0]
        self.assertEqual((loc["kind"], loc["action"], loc["target"]), ("file", "weles:open", "/tmp/notes.md:42:7"))
        rel_loc = self.plumb("tools/fs/plumber.hpp:65")[0]
        self.assertEqual((rel_loc["kind"], rel_loc["action"]), ("file", "weles:open"))
        self.assertTrue(rel_loc["target"].endswith("/tools/fs/plumber.hpp:65"), rel_loc["target"])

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

    def test_the_rules_file_under_its_first_name_is_read_while_alone(self):
        with tempfile.TemporaryDirectory() as td:
            (Path(td) / "zoria").mkdir()
            old = Path(td) / "zoria/plumbing.rules"
            old.write_text("kind=file match=\\.older$ verb=default -> nox:attach\n")
            env = {k: v for k, v in os.environ.items() if not k.startswith(("ZORIA_", "REVISH_", "ZAIAC_"))}
            env["XDG_CONFIG_HOME"] = td
            run = lambda: json.loads(subprocess.run([str(BIN), "styx", "--dry-run", "/tmp/a.older"], capture_output=True, text=True,
                                                    env=env, check=True).stdout.splitlines()[0])
            self.assertEqual(run()["action"], "nox:attach")
            (Path(td) / "zoria/styx.rules").write_text("kind=file match=\\.older$ verb=default -> clip:set\n")
            self.assertEqual(run()["action"], "clip:set")       # styx.rules once it is there

    def test_namespace_list_and_dry_run(self):
        r = subprocess.run([str(BIN), "ns", "list"], capture_output=True, text=True, check=True)
        for name in ("full", "work", "nox", "minimal", "airgap"):
            self.assertIn(name + "\t", r.stdout)
        dry = subprocess.run(
            [str(BIN), "ns", "run", "--mount", "/tmp/fake-zoria", "--profile", "airgap", "--dry-run", "--", "true"],
            capture_output=True,
            text=True,
            check=True,
        )
        self.assertIn("--unshare-net", dry.stdout)
        self.assertIn("--tmpfs /zoria", dry.stdout)
        self.assertIn("--tmpfs /tmp/fake-zoria", dry.stdout)

    def test_a_namespace_hides_the_real_folder_and_leaves_the_commands_options(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "zoria").mkdir()
            (Path(d) / "zaiac").symlink_to("zoria")
            dry = subprocess.run([str(BIN), "ns", "run", "--mount", d + "/zaiac", "--dry-run", "--", "mount-it", "--mount", "/other"], capture_output=True, text=True)
            self.assertIn(f"--tmpfs {os.path.realpath(d)}/zoria", dry.stdout)
            self.assertIn("mount-it --mount /other", dry.stdout)

    def test_fish_cli_and_completions_syntax(self):
        if not shutil.which("fish"):
            self.skipTest("fish not installed")
        subprocess.run(
            [
                "fish",
                "-n",
                str(FISH_CLI),
                str(ROOT / "integrations/fish/completions/zoria.fish"),
                str(ROOT / "integrations/fish/conf.d/zoria.fish"),
            ],
            check=True,
        )


class TableOfNodesTests(unittest.TestCase):
    """ROADMAP 8.1: the tree is described once, in tools/fs/nodes.hpp; what else lists it is made from it or checked."""

    @classmethod
    def setUpClass(cls):
        ensure_built()

    def nodes(self, *args):
        return subprocess.run([str(BIN), "nodes", *args], capture_output=True, text=True, check=True).stdout

    def test_the_daemon_serves_every_row_as_its_kind(self):
        self.assertEqual(self.nodes("--check").strip(), "ok")

    def test_the_readme_table_is_made_from_the_table(self):
        readme = (ROOT / "docs/zoriafs.md").read_text()      # out of README.md since 2026-12-19
        start = readme.index("<!-- zoria-nodes:")
        start = readme.index("\n", start) + 1
        end = readme.index("<!-- /zoria-nodes -->")
        self.assertEqual(readme[start:end], self.nodes("--markdown"),
                         "docs/zoriafs.md's table of the tree is out of date: run scripts/zoria-nodes-readme.sh")

    def test_the_shell_sends_every_state_section_the_table_names(self):
        rows = [line.split("\t") for line in self.nodes().splitlines()]
        named = {r[3] for r in rows if r[3] != "-"} - {"clip"}   # clip is sent apart (its own size and secrecy)
        import re
        qml = (ROOT / "services/ZoriaFs.qml").read_text()
        sent = set(re.findall(r'"(\w+)"', re.search(r"allSections:\s*\[([^\]]*)\]", qml).group(1)))
        self.assertEqual(named, sent, "ZoriaFs.qml's allSections and the table's state sections differ")

    def test_namespace_profiles_and_9p_follow_the_levels(self):
        rows = {r.split("\t")[0]: r.split("\t") for r in self.nodes().splitlines()}
        dry = lambda name: subprocess.run([str(BIN), "ns", "run", "--profile", name, "--dry-run", "--", "true"],
                                          capture_output=True, text=True, env={**os.environ, "ZORIA_FS": "/z"}).stdout
        nox, work, minimal = dry("nox"), dry("work"), dry("minimal")
        self.assertIn("--bind /z/styx /zoria/styx", nox)
        self.assertIn("--ro-bind /z/events /zoria/events", nox)
        self.assertNotIn("/z/clip", nox)
        self.assertNotIn("/z/locket", work)
        for entry in ["audio", "timers", "downloads", "panels", "pins", "tasks", "styx", "selection"]:
            self.assertIn("/z/" + entry + " /zoria/" + entry, work, entry + " is in the work profile")
        self.assertNotIn("/z/win", minimal)
        self.assertEqual(rows["win/*/event"][7], "-", "a file that waits is never served over 9P")
        self.assertEqual(rows["panels/*/ctl"][7], "9p-rw")


class OneViewPolicyTests(unittest.TestCase):
    """ROADMAP 8.6: the namespace profiles and 9P's desktop view are views of the one table."""

    @classmethod
    def setUpClass(cls):
        ensure_built()

    def binds(self, profile):
        out = subprocess.run([str(BIN), "ns", "run", "--profile", profile, "--dry-run", "--", "true"],
                             capture_output=True, text=True, env={**os.environ, "ZORIA_FS": "/z"}, check=True).stdout.split()
        return [(out[i] == "--bind", out[i + 1][3:]) for i in range(len(out) - 2)
                if out[i] in ("--bind", "--ro-bind") and out[i + 1].startswith("/z/")]

    def test_the_remote_profile_is_what_9p_exports(self):
        binds = dict((path, rw) for rw, path in self.binds("remote"))
        rows = {r.split("\t")[0]: r.split("\t") for r in subprocess.run([str(BIN), "nodes"], capture_output=True, text=True).stdout.splitlines()}
        for path, rw in binds.items():
            self.assertNotEqual(rows[path][7] if path in rows else "9p", "-", path + " is bound but 9P does not export it")
        self.assertEqual(binds.get("wires/status"), False)
        self.assertNotIn("wires", binds)
        self.assertEqual(binds.get("peers/index"), False)
        self.assertNotIn("peers", binds)
        self.assertEqual(binds.get("media/ctl"), True)
        self.assertEqual(binds.get("workspace"), True)
        self.assertEqual(binds.get("win"), False)
        for private in ("desktop.md", "clip", "alerts", "sonar", "strata", "nox", "locket", "ctl"):
            self.assertNotIn(private, binds)
        order = [path for _, path in self.binds("remote")]
        self.assertLess(order.index("media"), order.index("media/ctl"), "a folder is bound before its controls")

    def test_profiles_are_levels(self):
        seen = {name: {path for _, path in self.binds(name)} for name in ("minimal", "nox", "work", "full")}
        self.assertLess(seen["minimal"], seen["nox"])
        self.assertLess(seen["nox"], seen["work"])
        self.assertLess(seen["work"], seen["full"])
        self.assertEqual({p for rw, p in self.binds("nox") if rw}, {"styx"})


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
            self.fail(f"zoriafs did not become ready: ev={ev} stderr={err}")

        # Seed rich desktop state over stdin
        state = {
            "cmd": "state",
            "preset": "ATTACHE",
            "workspace": 2,
            "desktopMd": "# Desktop\nWorkspace 2\n- [1] alacritty: fish",
            "windows": [
                {"id": "1", "app": "alacritty", "title": "fish — zoria", "pid": 4242, "ws": 2, "geom": "0 0 1200 800", "cpu": 1.5, "focused": True},
                {"id": "2", "app": "firefox", "title": "Plan 9", "pid": 4343, "ws": 1, "geom": "10 10 900 700", "cpu": 12.3, "focused": False},
            ],
            "clip": {"now": "hello-clip", "history": "1\thello-clip\n2\told-clip"},
            "media": {"now": "Boards of Canada — Roygbiv [playing]"},
            "alerts": {"active": "", "history": "Screenshot\tSaved"},
            "sonar": {"notifications": True, "hosts": "firefox\t93.184.216.34\texample.com", "listen": "22/tcp\tsshd\tok", "firewall": "present=1 active=1"},
            "peers": [{"id": "peer-tp", "name": "ThinkPad", "addr": "192.168.1.44", "fp": "AA:BB", "known": True}],
            "nox": {"state": "connected=1 busy=0 mode=code to=local"},
            "locket": {"entries": "GitHub\tgithub.com\tre-v0", "keys": "gpg\tDEADBEEF\tre-v0"},
            "strata": {"today": "alacritty\t45m", "note": "Built zoriafs."},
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

    def send(self, obj):
        self.proc.stdin.write(json.dumps(obj) + "\n")
        self.proc.stdin.flush()

    def write_in_thread(self, rel, text):
        """A write that waits for the shell's answer: run it aside, so the test can answer."""
        import threading
        out = {}
        def go():
            try:
                with open(self.mnt / rel, "w") as f:
                    f.write(text)
                out["ok"] = True
            except OSError as e:
                out["errno"] = e.errno
        t = threading.Thread(target=go)
        t.start()
        return t, out

    def test_writes_wait_for_the_shells_answer(self):
        """ROADMAP 8.2: with a shell that answers, a write says what came of it: 0, EINVAL with the reason in `why`,
        or EIO when the shell stays silent for 2 s. Without the hello, nothing waits (an older shell)."""
        self.send({"cmd": "hello", "answers": True})
        time.sleep(0.05)
        t, out = self.write_in_thread("win/1/ctl", "focus\n")
        ev = read_event(self.proc)
        self.assertEqual((ev["ev"], ev["id"], ev["cmd"]), ("win", "1", "focus"))
        self.assertIn("ask", ev)
        self.assertTrue(t.is_alive(), "the write waits for the answer")
        self.send({"cmd": "answer", "ask": ev["ask"], "ok": True})
        t.join(3)
        self.assertEqual(out, {"ok": True})

        t, out = self.write_in_thread("win/2/ctl", "focus\n")
        ev = read_event(self.proc)
        self.send({"cmd": "answer", "ask": ev["ask"], "ok": False, "why": "window 2 has closed"})
        t.join(3)
        self.assertEqual(out, {"errno": errno.EINVAL})
        self.assertEqual((self.mnt / "why").read_text(), "win/2/ctl: window 2 has closed\n")

        start = time.monotonic()
        t, out = self.write_in_thread("media/ctl", "pause\n")
        self.assertEqual(read_event(self.proc)["ev"], "media")
        t.join(4)
        self.assertEqual(out, {"errno": errno.EIO})
        self.assertGreater(time.monotonic() - start, 1.8)
        self.assertIn("did not answer", (self.mnt / "why").read_text())

        # rm is a write too: unpinning waits for the shell
        t, out = self.write_in_thread("pins/ctl", "remove firefox\n")
        ev = read_event(self.proc)
        self.send({"cmd": "answer", "ask": ev["ask"], "ok": True})
        t.join(3)
        self.assertEqual(out, {"ok": True})

    def test_changes_are_counted_and_a_missed_one_asks_for_a_whole_snapshot(self):
        """ROADMAP 8.4: the shell sends only what changed, each message counted; a gap asks for a whole snapshot."""
        self.send({"cmd": "state", "seq": 1, "full": True, "preset": "VESPER"})
        self.send({"cmd": "state", "seq": 2, "workspace": 3})
        time.sleep(0.1)
        self.assertEqual((self.mnt / "preset").read_text(), "VESPER\n")
        self.assertEqual((self.mnt / "workspace").read_text(), "3\n")
        self.assertEqual((self.mnt / "win/index").read_text().count("\n"), 2, "a section not sent stays as it was")
        self.send({"cmd": "state", "seq": 5, "workspace": 4})
        self.assertEqual(read_event(self.proc), {"ev": "resync", "had": 2, "got": 5})
        self.send({"cmd": "state", "seq": 6, "full": True, "preset": "SLAB"})
        self.send({"cmd": "state", "seq": 7, "workspace": 1})
        self.assertIsNone(read_event(self.proc, timeout=0.3), "no resync after a whole snapshot")

    def test_a_shell_that_does_not_answer_is_not_waited_for(self):
        start = time.monotonic()
        (self.mnt / "win/1/ctl").write_text("focus\n")
        self.assertLess(time.monotonic() - start, 1.0)
        self.assertNotIn("ask", read_event(self.proc))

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

    def test_sonar_events_follow_shell_confirmation(self):
        journal = self.mnt / "events.log"                                                # `events` itself waits for more
        setting = self.mnt / "sonar/notifications"
        self.assertEqual(setting.read_text(), "on\n")
        (self.mnt / "sonar/ctl").write_text("mute\n")
        self.assertEqual(read_event(self.proc), {"ev": "sonar", "cmd": "mute"})
        self.assertEqual(journal.read_text(), "")
        self.proc.stdin.write(json.dumps({"cmd": "state", "sonar": {"notifications": False}})+"\n")
        self.proc.stdin.flush()
        for _ in range(50):
            if journal.read_text():
                break
            time.sleep(.02)
        self.assertEqual(setting.read_text(), "off\n")
        event = json.loads(journal.read_text())
        self.assertGreater(event.pop("t"), 1.7e12)                                         # Unix time in ms
        self.assertEqual(event, {"seq": 1, "topic": "sonar", "value": "off"})

    def test_control_writes_plumber_and_raven_dropbox(self):
        (self.mnt / "preset").write_text("VESPER\n")
        ev = read_event(self.proc)
        self.assertEqual(ev, {"ev": "preset", "name": "VESPER"})
        self.assertEqual((self.mnt / "preset").read_text().strip(), "VESPER")

        (self.mnt / "win/current/ctl").write_text("focus\n")
        ev = read_event(self.proc)
        self.assertEqual(ev, {"ev": "win", "id": "1", "cmd": "focus"})

        (self.mnt / "styx/send").write_text("lock | send:thinkpad | /tmp/report.pdf\n")
        ev1 = read_event(self.proc)
        ev2 = read_event(self.proc)
        self.assertEqual(ev1["action"], "locket:lock")
        self.assertEqual(ev2["action"], "raven:send")
        self.assertEqual(ev2["extra"], "thinkpad")
        log = (self.mnt / "styx.log").read_text()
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

        # the first names (Plan 9's plumber's, until 2026-12-18) still work, but the tree lists the new ones
        top = {p.name for p in self.mnt.iterdir()}
        self.assertTrue({"styx.rules", "styx.log", "styx"} <= top and not top & {"plumb", "plumb.rules", "plumb.log"}, top)
        self.assertIn("send", {p.name for p in (self.mnt / "styx").iterdir()})
        self.assertEqual((self.mnt / "plumb.rules").read_text(), (self.mnt / "styx.rules").read_text())
        self.assertEqual((self.mnt / "plumb.log").read_text(), (self.mnt / "styx.log").read_text())
        (self.mnt / "plumb").write_text("lock | /tmp/old-name.pdf\n")
        self.assertEqual(read_event(self.proc)["ev"], "plumb")
        # Live styx.rules hot reload
        (self.mnt / "styx.rules").write_text("kind=text match=^magic: verb=default -> alerts:notify\n")
        ev = read_event(self.proc)
        self.assertEqual(ev["ev"], "plumb_rules_reloaded")
        (self.mnt / "plumb").write_text("magic:hello\n")
        ev = read_event(self.proc)
        self.assertEqual(ev["action"], "alerts:notify")

    def state(self, **parts):
        self.proc.stdin.write(json.dumps(dict(cmd="state", **parts)) + "\n")
        self.proc.stdin.flush()
        time.sleep(0.05)

    def test_selection_is_one_literal_object_and_not_logged(self):
        target = self.mnt / "selection"
        self.assertIn(target, self.mnt.iterdir())
        before = (self.mnt / "styx.log").read_bytes()
        for text, action in [("https://example.org/", "open:url"),
                             ("close | win:42\nżółć", "clip:set")]:
            with target.open("r+b") as output:
                output.write(text.encode())
            event = read_event(self.proc)
            self.assertEqual((event["target"], event["action"]), (text, action))
        self.assertEqual(before, (self.mnt / "styx.log").read_bytes())
        self.assertEqual(target.read_bytes(), b"")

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
        with self.assertRaises(OSError):                                                  # not a thing a panel does: EINVAL, nothing sent
            (self.mnt / "panels/net/ctl").write_text("explode\n")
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
        with self.assertRaises(OSError):            # one bad line fails the whole write, and none of it is done
            (self.mnt / "pins/ctl").write_text("move alacritty -1\nmove alacritty 7\nremove org.kde.dolphin\nfly away\n")
        self.assertIsNone(read_event(self.proc, timeout=0.3))
        (self.mnt / "pins/ctl").write_text("move alacritty -1\nremove org.kde.dolphin\n")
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
        self.assertEqual(names, ["buy-milk.m3x9k2", "ctl", "etcpasswd.x..y", "index", "new", "water-the-plants.h1"])
        os.remove(self.mnt / "tasks/etcpasswd.x..y")
        self.assertEqual(read_event(self.proc), {"ev": "task", "cmd": "done", "id": "x/../y"})   # ticked by its real id
        self.assertEqual((self.mnt / "tasks/buy-milk.m3x9k2").read_text(), "Buy milk 14:30\n")
        self.assertEqual((self.mnt / "tasks/index").read_text(),
                         "buy-milk.m3x9k2\ttask\t2026-12-10\t14:30\tBuy milk\nwater-the-plants.h1\thabit\t-\t-\tWater the plants\n")
        os.remove(self.mnt / "tasks/buy-milk.m3x9k2")
        self.assertEqual(read_event(self.proc), {"ev": "task", "cmd": "done", "id": "m3x9k2"})
        self.assertEqual(sorted(os.listdir(self.mnt / "tasks")), ["ctl", "index", "new", "water-the-plants.h1"])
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
        self.assertEqual(sorted(os.listdir(self.mnt / "tasks")), ["ctl", "index", "new", "water-the-plants.h1", "water-the-plants.zz"])

    def test_malformed_control_writes_fail_and_change_nothing(self):
        # what the first live run of ZORIA found (ROADMAP open work 4): these used to return 0 and some still acted
        for path, value in [("workspace", "abc"), ("workspace", "0"), ("audio/volume", "300"), ("audio/ctl", "volume 300"),
                            ("audio/ctl", "louder"), ("audio/mute", "maybe"), ("timers/new", "banana"), ("timers/ctl", "fly 1"),
                            ("downloads/new", "not a url"), ("media/ctl", "dance"), ("pins/ctl", "move app 2"),
                            ("panels/net/ctl", "explode"), ("tasks/ctl", "zap buy-milk.m3x9k2"), ("tasks/ctl", "drop nothing")]:
            with self.subTest(path=path, value=value):
                with self.assertRaises(OSError) as raised:
                    with open(self.mnt / path, "w") as f:
                        f.write(value + "\n")
                self.assertEqual(raised.exception.errno, errno.EINVAL)
        with open(self.mnt / "workspace", "w") as f:            # a good one still goes through, as the first event
            f.write("3\n")
        self.assertEqual(read_event(self.proc), {"ev": "workspace", "num": 3})
        for value, duration in [("25m Tea", "25m"), ("1h30", "1h30"), ("5:00 Eggs", "5:00"), ("90s", "90s")]:
            (self.mnt / "timers/new").write_text(value + "\n")
            self.assertEqual(read_event(self.proc)["duration"], duration)
        # a shell's echo hears it too: the whole line is checked in write(2), not only at close
        r = subprocess.run(["sh", "-c", f'echo 300 > "{self.mnt}/audio/volume"'], capture_output=True, text=True, timeout=10)
        self.assertNotEqual(r.returncode, 0)

    def test_tasks_ctl_drops_a_task_without_ticking_and_counts_them_in_events(self):
        with open(self.mnt / "tasks/ctl", "w") as f:
            f.write("drop buy-milk.m3x9k2\n")
        self.assertEqual(read_event(self.proc), {"ev": "task", "cmd": "drop", "id": "m3x9k2"})
        self.assertNotIn("buy-milk.m3x9k2", os.listdir(self.mnt / "tasks"))
        with self.assertRaises(OSError):                      # a habit is not dropped from here
            with open(self.mnt / "tasks/ctl", "w") as f:
                f.write("drop water-the-plants.h1\n")
        with open(self.mnt / "tasks/ctl", "w") as f:
            f.write("done water-the-plants.h1\n")
        self.assertEqual(read_event(self.proc), {"ev": "task", "cmd": "done", "id": "h1"})
        self.state(tasks=[{"id": "h1", "text": "Water the plants", "day": "", "at": "", "habit": True}])
        self.state(tasks=[])
        events = [json.loads(l) for l in (self.mnt / "events.log").read_text().splitlines()]
        counts = [e["value"] for e in events if e["topic"] == "tasks"]
        self.assertEqual(counts[-1], "0")
        self.assertTrue(all(isinstance(e.get("t"), int) and e["t"] > 1.7e12 for e in events), events)

    def test_a_minimised_window_never_takes_the_focus_event(self):
        win = lambda i, focused, minimized=False: {"id": i, "app": "a" + i, "title": "T" + i, "pid": 0, "ws": 1, "geom": "",
                                                    "cpu": 0, "focused": focused, "minimized": minimized}
        self.state(windows=[win("1", True), win("5", True, True)])
        self.state(windows=[win("1", False), win("5", True, True)])
        self.state(windows=[win("1", True), win("5", True, True)])
        focus = [json.loads(l)["value"] for l in (self.mnt / "events.log").read_text().splitlines() if '"focus"' in l]
        self.assertNotIn("5", focus)
        self.assertEqual(os.readlink(self.mnt / "win/current"), "1")

    def test_a_window_keeps_its_path_while_others_open_and_close(self):
        # the ids are the shell's to give (services/ZoriaFs.qml gives each window one for as long as it lives); here:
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
        env = dict(os.environ, ZORIA_FS=str(self.mnt))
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
        run = self.base / "run"
        run.mkdir()
        r = subprocess.run([str(BIN), "serve", "--mount", "/proc/nowhere/zoria"], capture_output=True, text=True, timeout=10, stdin=subprocess.DEVNULL,
                           env={**os.environ, "XDG_RUNTIME_DIR": str(run)})
        self.assertNotEqual(r.returncode, 0)                        # a place that cannot be mounted on: said, and ended
        self.assertIn("zoriafs:", r.stderr)
        self.assertEqual(list(run.iterdir()), [], "a mount that failed left its drop folder behind")

    def cli(self, *args, mount=None):
        env = dict(os.environ, ZORIA_FS=str(mount or self.mnt))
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
        wrong = [(("panel", "open", "nothing"), 1, "no panel 'nothing'"), (("panel", "explode", "net"), 2, "zoria pane"),
                 (("pane", "open"), 2, "zoria pane"), (("pins", "remove", "not-pinned"), 1, "is not pinned"),
                 (("pins", "move", "firefox", "sideways"), 2, "zoria pins"), (("pins", "add", "../../etc"), 2, "not an application's id"),
                 (("pins", "remove", "index"), 2, "not an application's id"), (("task", "done", "no-such"), 1, "no open task"),
                 (("task", "done"), 2, "zoria task"), (("task", "add"), 2, "zoria task"),
                 (("win", "focus", "99"), 1, "no window '99'"), (("cat",), 2, "zoria read PATH"), (("read",), 2, "zoria read PATH"),
                 (("send", "nobody", "/etc/hostname"), 1, "is not online"),
                 (("frobnicate",), 2, "unknown command")]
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

    def test_ninep_exports_scoped_desktop_view_and_rejects_private_paths(self):
        env = dict(os.environ, ZORIA_FS=str(self.mnt))
        r_ls = subprocess.run([str(BIN), "9p", "ls"], env=env, capture_output=True, text=True, timeout=10)
        self.assertEqual(r_ls.returncode, 0, r_ls.stderr)
        listed = set(r_ls.stdout.split())
        self.assertTrue({"preset", "workspace", "win/", "panels/", "pins/", "tasks/", "media/", "audio/", "timers/", "downloads/"}.issubset(listed), listed)
        self.assertTrue(listed.isdisjoint({"clip/", "locket/", "ctl", "nox/"}), listed)
        r_ws = subprocess.run([str(BIN), "9p", "cat", "workspace"], env=env, capture_output=True, text=True, timeout=10)
        self.assertEqual((r_ws.returncode, r_ws.stdout), (0, "2\n"))
        r_priv = subprocess.run([str(BIN), "9p", "cat", "clip/now"], env=env, capture_output=True, text=True, timeout=10)
        self.assertNotEqual(r_priv.returncode, 0)
        self.assertIn("outside desktop view", r_priv.stderr)
        r_wires = subprocess.run([str(BIN), "9p", "cat", "wires/status"], env=env, capture_output=True, text=True, timeout=10)
        self.assertEqual(r_wires.returncode, 0, r_wires.stderr)
        self.assertIn('"active"', r_wires.stdout)
        r_ctl = subprocess.run([str(BIN), "9p", "cat", "wires/ctl"], env=env, capture_output=True, text=True, timeout=10)
        self.assertNotEqual(r_ctl.returncode, 0)
        r_wr = subprocess.run([str(BIN), "9p", "write", "workspace", "3"], env=env, capture_output=True, text=True, timeout=10)
        self.assertEqual(r_wr.returncode, 0, r_wr.stderr)
        self.assertEqual(read_event(self.proc), {"ev": "workspace", "num": 3})
        r_au = subprocess.run([str(BIN), "9p", "write", "audio/ctl", "mute"], env=env, capture_output=True, text=True, timeout=10)
        self.assertEqual(r_au.returncode, 0, r_au.stderr)
        self.assertEqual(read_event(self.proc), {"ev": "audio", "cmd": "mute"})

    def test_wires_validates_rules_rejects_cycles_and_drives_session_events(self):
        env = dict(os.environ, ZORIA_FS=str(self.mnt))
        good = self.base / "good-wires.json"
        good.write_text(json.dumps({
            "version": 1,
            "rules": [
                {"id": "open_net_on_ws4", "on": {"topic": "workspace", "value": "4"},
                 "action": {"path": "panels/net/ctl", "value": "open"}},
                {"id": "mute_on_timer_done", "on": {"topic": "timer", "value": "done"},
                 "action": {"path": "audio/ctl", "value": "mute"}},
                {"id": "quieter_on_ws5", "on": {"topic": "workspace", "value": "5"},
                 "action": {"path": "audio/ctl", "value": "vol 40"}},
            ]
        }))
        r_ok = subprocess.run([str(BIN), "wires", "check", str(good)], env=env, capture_output=True, text=True, timeout=10)
        self.assertEqual(r_ok.returncode, 0, r_ok.stderr)
        for bad_rule in (
            {"id": "loop_ws", "on": {"topic": "workspace", "value": "2"}, "action": {"path": "workspace", "value": "3"}},
            {"id": "loop_audio", "on": {"topic": "audio", "value": "muted"}, "action": {"path": "audio/ctl", "value": "unmute"}},
        ):
            bad = self.base / f"{bad_rule['id']}.json"
            bad.write_text(json.dumps({"version": 1, "rules": [bad_rule]}))
            r_bad = subprocess.run([str(BIN), "wires", "check", str(bad)], env=env, capture_output=True, text=True, timeout=10)
            self.assertNotEqual(r_bad.returncode, 0)
            self.assertIn("rule cycle", r_bad.stderr)
        r_start = subprocess.run([str(BIN), "wires", "start", str(good)], env=env, capture_output=True, text=True, timeout=10)
        self.assertEqual(r_start.returncode, 0, r_start.stderr)
        self.assertIn("open_net_on_ws4", (self.mnt / "wires/status").read_text())
        self.state(timers={"items": [{"id": "1", "label": "Tea", "durationMs": 60000, "endsAtMs": 0, "leftMs": 0, "paused": False, "done": False}]})
        self.state(workspace=4)
        self.assertEqual(read_event(self.proc), {"ev": "panel", "key": "net", "cmd": "open"})
        self.state(timers={"items": [{"id": "1", "label": "Tea", "durationMs": 60000, "endsAtMs": 0, "leftMs": 0, "paused": False, "done": True}]})
        self.assertEqual(read_event(self.proc), {"ev": "audio", "cmd": "mute"})
        self.state(workspace=5)
        self.assertEqual(read_event(self.proc), {"ev": "audio", "cmd": "volume", "arg": "40"})      # the words a write there takes

    def tell(self, **c):
        self.proc.stdin.write(json.dumps(c) + "\n")
        self.proc.stdin.flush()

    def test_the_patchbays_cables_fire_beside_the_session_rules(self):
        """PRESETS D58: the shell sends its cables; they hear moments (a job, a screenshot), and say which cable fired."""
        def rule(i, topic, path, act, **on):
            return {"id": i, "on": {"topic": topic, **on}, "action": {"path": path, "value": act}}
        self.tell(cmd="cables", rules=[
            rule("c1", "job", "ctl", "notify Built | the job is done", value="done"),
            rule("c2", "shot", "nox/ask", "what is in my last screenshot?"),
            rule("c3", "focus", "media/ctl", "pause", key="Firefox"),
            rule("c4", "build", "jobs/run", "cable", value="ended"),
            rule("c5", "download", "panels/net/ctl", "open", value="done")])
        self.assertEqual(read_event(self.proc), {"ev": "cables", "ok": True, "why": ""})
        self.tell(cmd="happened", topic="job", value="failed")                 # not what c1 waits for
        self.tell(cmd="happened", topic="job", value="done")
        self.assertEqual(read_event(self.proc), {"ev": "ctl", "line": "notify Built | the job is done", "cable": "c1"})
        self.tell(cmd="happened", topic="job", value="done")                   # within 2 s: once
        self.tell(cmd="happened", topic="secret", value="done")                # no such moment
        self.tell(cmd="happened", topic="shot", value="text")
        self.assertEqual(read_event(self.proc), {"ev": "nox", "kind": "ask", "text": "what is in my last screenshot?", "cable": "c2"})
        self.tell(cmd="happened", topic="build", value="ended")
        self.assertEqual(read_event(self.proc), {"ev": "cable_run", "cable": "c4"})        # never the command itself
        self.tell(cmd="cable_test", id="c5")
        self.assertEqual(read_event(self.proc), {"ev": "panel", "key": "net", "cmd": "open", "cable": "c5"})
        self.state(windows=[{"id": "1", "app": "Alacritty", "title": "a", "focused": True}, {"id": "2", "app": "firefox", "title": "b"}])
        self.state(windows=[{"id": "1", "app": "Alacritty", "title": "a"}, {"id": "2", "app": "firefox", "title": "b", "focused": True}])
        self.assertEqual(read_event(self.proc), {"ev": "media", "cmd": "pause", "cable": "c3"})
        # a circle is refused, and the cables before stay
        self.tell(cmd="cables", rules=[rule("p", "preset", "ctl", "preset GHOST")])
        no = read_event(self.proc)
        self.assertFalse(no["ok"])
        self.assertIn("cycle", no["why"])
        self.tell(cmd="cable_test", id="c1")
        self.assertEqual(read_event(self.proc)["cable"], "c1")
        # the session's rules know nothing of them, and the other way round
        self.assertNotIn("c1", (self.mnt / "wires/status").read_text())
        self.tell(cmd="cables", rules=[])
        self.assertTrue(read_event(self.proc)["ok"])

    def test_a_rule_cannot_bring_a_command_or_leave_over_9p(self):
        env = dict(os.environ, ZORIA_FS=str(self.mnt))
        def run(mode, path, value, *more):
            f = self.base / "one.json"
            f.write_text(json.dumps({"version": 1, "rules": [{"id": "r", "on": {"topic": "job"}, "action": {"path": path, "value": value}}]}))
            return subprocess.run([str(BIN), "wires", mode, str(f), *more], env=env, capture_output=True, text=True, timeout=10)
        self.assertEqual(run("check", "ctl", "lock").returncode, 0)
        for path, value in (("jobs/run", "rm -r ~"), ("ctl", "reload"), ("ctl", "notify"), ("ctl", "lock now"), ("locket/ctl", "x")):
            self.assertNotEqual(run("check", path, value).returncode, 0, (path, value))
        r = run("test", "ctl", "lock", "r")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("only in session rules", r.stderr)

    def test_audio_timers_and_downloads_work_as_plan9_files_and_cli(self):
        now_ms = int(time.time() * 1000)
        self.state(
            audio={"volume": 70, "muted": False, "micVolume": 85, "micMuted": True,
                   "sinks": "42\t*\t70\tlive\tSpeakers\n", "streams": "91\t100\tlive\tLACQUER\n"},
            timers={
                "items": [
                    {"id": "1", "label": "Green tea", "durationMs": 120000, "endsAtMs": now_ms + 95000, "leftMs": 0, "paused": False, "done": False},
                    {"id": "2", "label": "Stretch", "durationMs": 60000, "endsAtMs": 0, "leftMs": 45000, "paused": True, "done": False},
                ],
                "sw": {"running": True, "startedMs": now_ms - 12500, "accumMs": 0, "laps": "lap 1\t00:05.0\t+00:05.0\n"},
            },
            downloads=[
                {"id": "1", "status": "running", "pct": "42%", "speed": "3.1MB/s", "eta": "00:14",
                 "tool": "curl", "mode": "file", "title": "archive.tar.zst", "url": "https://example.org/archive.tar.zst", "file": ""},
            ],
        )
        # Audio files
        self.assertEqual((self.mnt / "audio/volume").read_text(), "70\n")
        self.assertEqual((self.mnt / "audio/mute").read_text(), "off\n")
        self.assertEqual((self.mnt / "audio/mic").read_text(), "85\tmuted\n")
        self.assertIn("Speakers", (self.mnt / "audio/sinks").read_text())
        self.assertIn("LACQUER", (self.mnt / "audio/streams").read_text())
        (self.mnt / "audio/volume").write_text("+15\n")
        self.assertEqual((self.mnt / "audio/volume").read_text(), "85\n")
        self.assertEqual(read_event(self.proc), {"ev": "audio", "cmd": "volume", "arg": "+15"})
        (self.mnt / "audio/mute").write_text("on\n")
        self.assertEqual((self.mnt / "audio/mute").read_text(), "on\n")
        self.assertEqual(read_event(self.proc), {"ev": "audio", "cmd": "mute"})

        # Timers: remaining time computed on read without polling pushes
        t_idx = (self.mnt / "timers/index").read_text()
        self.assertIn("1\trunning\t01:3", t_idx)
        self.assertIn("Green tea", t_idx)
        self.assertIn("2\tpaused\t00:45\t01:00\tStretch\n", t_idx)
        self.assertIn("running\t00:1", (self.mnt / "timers/stopwatch").read_text())
        (self.mnt / "timers/new").write_text("25m Bread\n")
        self.assertEqual(read_event(self.proc), {"ev": "timer", "cmd": "add", "duration": "25m", "label": "Bread"})
        os.remove(self.mnt / "timers/1")
        self.assertEqual(read_event(self.proc), {"ev": "timer", "cmd": "rm", "id": "1"})
        self.assertNotIn("1", os.listdir(self.mnt / "timers"))

        # Downloads: queue clips & remove via rm
        self.assertIn("1\trunning\t42%\t3.1MB/s\t00:14\tcurl\tarchive.tar.zst\t-\n", (self.mnt / "downloads/index").read_text())
        (self.mnt / "downloads/new").write_text("audio 01:00-02:30 https://example.org/talk\n")
        self.assertEqual(read_event(self.proc), {"ev": "download", "cmd": "add", "url": "https://example.org/talk",
                                                 "mode": "audio", "from": "01:00", "to": "02:30"})
        os.remove(self.mnt / "downloads/1")
        self.assertEqual(read_event(self.proc), {"ev": "download", "cmd": "rm", "id": "1"})
        self.assertNotIn("1", os.listdir(self.mnt / "downloads"))

        # Fish CLI 4-letter commands: vols, time, grab
        if shutil.which("fish"):
            self.state(downloads=[{"id": "5", "status": "queued", "pct": "", "speed": "", "eta": "",
                                   "tool": "yt-dlp", "mode": "audio", "title": "talk", "url": "https://example.org/talk", "file": ""}])
            rc, out, _ = self.cli("vols")
            self.assertEqual(rc, 0)
            self.assertIn("volume\t85%\tmute=on", out)
            self.assertEqual(self.cli("vols", "hear")[0], 0)
            self.assertEqual(read_event(self.proc), {"ev": "audio", "cmd": "unmute"})
            self.assertEqual(self.cli("vols", "pick", "42")[0], 0)
            self.assertEqual(read_event(self.proc), {"ev": "audio", "cmd": "sink", "arg": "42"})
            self.assertEqual(self.cli("time", "make", "10m", "Coffee")[0], 0)
            self.assertEqual(read_event(self.proc), {"ev": "timer", "cmd": "add", "duration": "10m", "label": "Coffee"})
            self.assertEqual(self.cli("time", "play", "2")[0], 0)
            self.assertEqual(read_event(self.proc), {"ev": "timer", "cmd": "resume", "id": "2"})
            rc_t, _, err_t = self.cli("time", "drop", "99")
            self.assertEqual(rc_t, 1)
            self.assertIn("no timer '99'", err_t)
            self.assertEqual(self.cli("grab", "--audio", "--clip", "00:10-00:40", "https://example.org/song")[0], 0)
            self.assertEqual(read_event(self.proc), {"ev": "download", "cmd": "add", "url": "https://example.org/song",
                                                     "mode": "audio", "from": "00:10", "to": "00:40"})
            self.assertEqual(self.cli("grab", "drop", "5")[0], 0)
            self.assertEqual(read_event(self.proc), {"ev": "download", "cmd": "cancel", "id": "5"})
            rc_g, _, err_g = self.cli("grab", "drop", "99")
            self.assertEqual(rc_g, 1)
            self.assertIn("no download '99'", err_g)

    def test_linux_namespaces_filter_zoria_tree(self):
        if not shutil.which("bwrap"):
            self.skipTest("bubblewrap not installed")
        # Run inside `nox` namespace: /zoria/desktop.md & /zoria/win/1/app exist; /zoria/locket, /zoria/clip, /zoria/ctl do NOT;
        # and the unfiltered host mountpoint is masked!
        script = (
            'test -r /zoria/desktop.md && '
            'test "$(cat /zoria/win/1/app)" = "alacritty" && '
            'test ! -e /zoria/locket && '
            'test ! -e /zoria/clip && '
            'test ! -e /zoria/ctl && '
            f'test ! -e "{self.mnt}/locket" && '
            'echo "$ZORIA_NS:$ZORIA_FS"'
        )
        r = subprocess.run(
            [str(BIN), "ns", "run", "--mount", str(self.mnt), "--profile", "nox", "--", "sh", "-c", script],
            capture_output=True,
            text=True,
        )
        if r.returncode != 0 and ("setting up uid map" in r.stderr or "No permissions to create new namespace" in r.stderr):
            self.skipTest(f"unprivileged user namespaces disabled: {r.stderr.strip()}")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(r.stdout.strip(), "nox:/zoria")

        # Run inside `minimal` namespace with --work <proj>: /work exists and /zoria/preset is read-only!
        proj = self.base / "proj"
        proj.mkdir()
        (proj / "hello.txt").write_text("from-work")
        r2 = subprocess.run(
            [
                str(BIN), "ns", "run", "--mount", str(self.mnt), "--profile", "minimal",
                "--work", str(proj), "--", "sh", "-c",
                'test "$(pwd)" = "/work" && test "$(cat /work/hello.txt)" = "from-work" && ! (echo HACK > /zoria/preset 2>/dev/null)'
            ],
            capture_output=True,
            text=True,
        )
        self.assertEqual(r2.returncode, 0, r2.stdout + r2.stderr)

        # Run inside `airgap` namespace (--unshare-net): only loopback exists in /sys/class/net or `ip`/proc net!
        r3 = subprocess.run(
            [
                str(BIN), "ns", "run", "--mount", str(self.mnt), "--profile", "airgap", "--",
                "sh", "-c", 'test "$ZORIA_NS" = "airgap" && test -r /zoria/desktop.md && test ! -e /zoria/locket'
            ],
            capture_output=True,
            text=True,
        )
        self.assertEqual(r3.returncode, 0, r3.stdout + r3.stderr)


if __name__ == "__main__":
    unittest.main()
