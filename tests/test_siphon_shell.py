"""The shell's side of SIPHON (services/Downloads.qml) with the real program, on a bus and in a home of their own, off the
screen: what the shell says arrives in its order, the queue comes back, a download outlives the shell, and a shell without
the program goes on."""
import json
import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = """#!/bin/sh
for u; do :; done
case $u in *slow*) echo "PROG 40%|1MiB/s|00:09|9MiB"; exec sleep 60 ;; *bad*) echo "ERROR: gone" >&2; exit 3 ;; esac
echo "TITLE A film"; echo "PROG 100%|||"; echo "FILE $PWD/film.mp4"
"""


@unittest.skipUnless(shutil.which("qs") and shutil.which("dbus-daemon"), "requires Quickshell and dbus-daemon")
class Shell(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "siphon"], capture_output=True)
        if not (ROOT / "bin/zoria-siphon").exists():
            raise unittest.SkipTest("SIPHON cannot be built here")

    def setUp(self):
        t = tempfile.TemporaryDirectory(prefix="siphon-shell-", ignore_cleanup_errors=True)
        self.addCleanup(t.cleanup)
        self.d = d = Path(t.name)
        for name in ("tools", "run", "home", "shell/services", "shell/config", "shell/scripts", "shell/bin"):
            (d / name).mkdir(parents=True, mode=0o700)
        for name in ("yt-dlp", "aria2c", "curl"):
            (d / "tools" / name).write_text(TOOL)
            (d / "tools" / name).chmod(0o755)
        (d / "tools/notify-send").write_text("#!/bin/sh\n")
        (d / "tools/notify-send").chmod(0o755)
        shutil.copy(ROOT / "services/Downloads.qml", d / "shell/services")
        shutil.copy(ROOT / "scripts/app.sh", d / "shell/scripts")
        (d / "shell/bin/zoria-siphon").symlink_to(ROOT / "bin/zoria-siphon")
        (d / "shell/config/Config.qml").write_text('pragma Singleton\nimport QtQuick\nQtObject { property string downloadDir: "Got here"; property int downloadParallel: 3 }\n')
        (d / "shell/services/Panels.qml").write_text('pragma Singleton\nimport QtQuick\nQtObject { property var ran: []; function run(k, a) { ran = ran.concat([k + ":" + a.join(" ")]) } }\n')
        (d / "shell/shell.qml").write_text("""import QtQuick
import Quickshell
import Quickshell.Io
import qs.services
ShellRoot {
    id: root
    property var over: []
    Connections { target: Downloads; function onEnded(status) { root.over = root.over.concat([status]) } }
    IpcHandler {
        target: "t"
        function run(js: string): string { return String(JSON.stringify(new Function("D", "P", "over", "return " + decodeURIComponent(js))(Downloads, Panels, root.over))) }
    }
}
""")
        clean = {k: v for k, v in os.environ.items() if not k.startswith(("ZORIA_", "ZAIAC_", "REVISH_", "XDG_", "WAYLAND", "DISPLAY", "HYPRLAND"))}
        self.env = {**clean, "PATH": f"{d}/tools:/usr/bin:/bin", "HOME": f"{d}/home", "XDG_RUNTIME_DIR": f"{d}/run", "QT_QPA_PLATFORM": "offscreen"}
        bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address=1", f"--address=unix:path={d}/bus"], env=self.env, stdout=subprocess.PIPE, text=True)
        self.addCleanup(lambda: (bus.kill(), bus.wait(), bus.stdout.close()))
        self.env["DBUS_SESSION_BUS_ADDRESS"] = bus.stdout.readline().strip()
        self.addCleanup(self.end_siphon)
        self.shell = None
        self.addCleanup(lambda: self.stop())

    def start(self):
        with open(self.d / "log", "a") as log:
            self.shell = subprocess.Popen(["qs", "--no-color", "-p", str(self.d / "shell")], env=self.env, stdout=log, stderr=subprocess.STDOUT)
        self.until("true", True)

    def stop(self):
        if self.shell and self.shell.poll() is None:
            self.shell.terminate()
            self.shell.wait(10)

    def state(self):
        try:
            return json.loads((self.d / "run/siphon.json").read_text())
        except (OSError, ValueError):
            return {}

    def end_siphon(self):
        if pid := self.state().get("pid"):
            os.kill(pid, 15)

    def js(self, code):
        from urllib.parse import quote
        out = subprocess.run(["qs", "-p", str(self.d / "shell"), "ipc", "call", "t", "run", quote(code, safe="")], env=self.env, capture_output=True, text=True, timeout=10).stdout.strip()
        try:
            return json.loads(out)
        except ValueError:
            return out

    def until(self, code, want, seconds=8):
        end = time.time() + seconds
        while time.time() < end:
            if (got := self.js(code)) == want:
                return
            time.sleep(0.1)
        self.fail(f"{code}: {got!r}, not {want!r}\n" + (self.d / "log").read_text()[-1500:])

    def test_orders_queue_and_a_restart(self):
        self.start()
        conf = self.d / "home/.config/siphon/siphon.json"
        self.until("D.jobs.length", 0)
        for _ in range(50):
            if conf.exists():
                break
            time.sleep(0.1)
        self.assertEqual({k: json.loads(conf.read_text())[k] for k in ("dir", "parallel")}, {"dir": "~/Got here", "parallel": 3})   # the shell's settings, taken over
        self.assertEqual(self.state(), {})                            # and nothing runs for it
        # said at once, by a program that is not running yet: its order is kept
        self.js('[D.report("dragnet:1", "a, b", "https://a/1", 0.2, "1 MB", "running", ""), D.report("dragnet:1", "", "https://a/1", 0.9, "", "running", ""),'
                ' D.report("dragnet:1", "", "https://a/1", 1, "", "done", "/x/a"), D.add("https://site/slow", "auto"), D.add("https://site/bad", "video", "1:30", "2:00"), 1]')
        self.until("D.jobs.map(j => j.title + ' ' + j.status)", ["a, b done", "site/slow running", "site/bad failed"])
        self.assertEqual(self.js("over.sort()"), ["done", "failed"])
        self.assertEqual(self.js("[D.runningCount, D.queuedCount, D.jobs[2].part]"), [1, 0, "01:30 – 02:00"])
        self.assertIs(self.js('D.add("file:///etc/passwd")'), False)
        self.js('D.prepare("https://site/a,b")')
        self.assertEqual(self.js("P.ran"), ["dl:https://site/a,b"])
        # the shell goes and comes back: the download went on, and what ended before is not news
        pid = self.state()["pid"]
        self.stop()
        time.sleep(0.5)
        self.assertTrue(Path(f"/proc/{pid}").exists())
        self.start()
        self.until("D.runningCount", 1)
        self.assertEqual(self.js("over"), [])
        self.js("D.cancel(D.jobs[1])")
        self.until("D.jobs[1].status", "cancelled")
        self.js("D.clearFinished()")
        self.until("D.jobs.length", 0)

    def test_one_that_crashed_and_none_at_all(self):
        (self.d / "run/siphon.json").write_text(json.dumps({"pid": 999999999, "jobs": [{"id": 1, "status": "running"}]}))
        (self.d / "shell/bin/zoria-siphon").unlink()
        self.start()
        self.until("D.runningCount", 0)
        self.js('[D.add("https://site/a"), D.add("https://site/b"), 1]')     # app.sh says it is missing; the shell goes on
        self.until("D.orders.length", 0)
        self.assertEqual(self.js("D.jobs"), [])
        (self.d / "run/siphon.json").unlink()


if __name__ == "__main__":
    unittest.main()
