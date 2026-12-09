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
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        rem = max(0.05, deadline - time.monotonic())
        r, _, _ = select.select([proc.stdout], [], [], rem)
        if r:
            line = proc.stdout.readline()
            if not line:
                return None
            line = line.strip()
            if line:
                return json.loads(line)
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

    def test_fish_cli_against_live_mount(self):
        if not shutil.which("fish"):
            self.skipTest("fish not installed")
        env = dict(os.environ, ZAIAC_FS=str(self.mnt))
        r = subprocess.run([str(FISH_CLI), "preset"], env=env, capture_output=True, text=True, check=True)
        self.assertEqual(r.stdout.strip(), "ATTACHE")
        r = subprocess.run([str(FISH_CLI), "win", "list"], env=env, capture_output=True, text=True, check=True)
        self.assertIn("alacritty", r.stdout)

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
