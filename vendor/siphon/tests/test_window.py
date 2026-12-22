"""SIPHON's window (window.cpp) and the program itself (its door, its command line), with stand-ins for the downloaders,
off the screen, in a home and on a bus of their own."""
import json
import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TMP = tempfile.TemporaryDirectory(prefix="siphon-win-", ignore_cleanup_errors=True)
OUT = Path(TMP.name)
TOOL = """#!/bin/sh
printf '%s\\n' "$(basename "$0") $*" >> "$LOG"
case "$*" in *--skip-download*) case "$*" in *lecture*) sleep 0.1; echo '{"title": "Lecture on tides", "duration": 4360, "is_live": false}'; exit 0;; esac; exit 1;; esac
for u; do :; done
case $u in
*slow*) echo "PROG 40%|1MiB/s|00:09|9MiB"; sleep 300 ;;
*bad*) echo "ERROR: gone" >&2; exit 3 ;;
*) echo "TITLE Lecture on tides"; echo "PROG 100%|||"; echo "FILE $PWD/film.mp4" ;;
esac
"""


def home(name):
    d = OUT / name
    (d / "bin").mkdir(parents=True)
    (d / "run").mkdir(mode=0o700)
    for t in ("yt-dlp", "aria2c", "curl"):
        (d / "bin" / t).write_text(TOOL)
        (d / "bin" / t).chmod(0o755)
    (d / "bin/notify-send").write_text('#!/bin/sh\nprintf "%s\\n" "$*" >> "$HOME/told"\n')
    (d / "bin/notify-send").chmod(0o755)
    return d, {"PATH": f"{d}/bin:/usr/bin:/bin", "HOME": str(d), "LOG": f"{d}/log", "LANG": "C.UTF-8", "XDG_CONFIG_HOME": f"{d}/config", "XDG_RUNTIME_DIR": f"{d}/run",
               "QT_QPA_PLATFORM": "offscreen", "DBUS_SESSION_BUS_ADDRESS": "unix:path=/nonexistent"}


def setUpModule():
    env = {**os.environ}
    jobs = [subprocess.Popen(["sh", str(ROOT / "build.sh"), str(OUT)], env={**env, **more}, stdout=subprocess.DEVNULL) for more in ({}, {"MAIN": "tests/window.cpp"})]
    assert all([j.wait() == 0 for j in jobs])


class Window(unittest.TestCase):
    def test_used_like_a_person_does(self):
        d, env = home("person")
        if os.environ.get("SIPHON_PICTURES"):
            env["SIPHON_PICTURES"] = os.environ["SIPHON_PICTURES"]
        r = subprocess.run([OUT / "window"], env=env, capture_output=True, text=True, timeout=60)
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "good\n", ""))
        said = (d / "log").read_text()
        self.assertEqual(said.count("--skip-download"), 1 + 0, said)  # the link that was replaced at once was never asked about
        self.assertIn("--download-sections *90-165", said)


class Program(unittest.TestCase):
    def setUp(self):
        self.d, self.env = home(self.id().rsplit(".", 1)[1])
        bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address=1", f"--address=unix:path={self.d}/bus"], env=self.env, stdout=subprocess.PIPE, text=True)
        self.addCleanup(lambda: (bus.kill(), bus.wait(), bus.stdout.close()))
        self.env["DBUS_SESSION_BUS_ADDRESS"] = bus.stdout.readline().strip()

    def run_(self, *a, order=None, code=0):
        r = subprocess.run([OUT / "siphon", *a], env=self.env, input=json.dumps(order) if order else "", capture_output=True, text=True, timeout=15)
        self.assertEqual(r.returncode, code, r)
        return json.loads(r.stdout) if r.stdout.startswith("{") else r.stdout

    def start(self, *a):
        p = subprocess.Popen([OUT / "siphon", *a], env=self.env, stdout=subprocess.DEVNULL)
        self.addCleanup(lambda: (p.kill(), p.wait()))
        for _ in range(100):
            if self.run_("--state"):
                return p
            time.sleep(0.05)
        self.fail("it did not start")

    def wait(self, what, *a):
        for _ in range(100):
            if what():
                return
            time.sleep(0.05)
        self.fail(a or "too long")

    def test_the_command_line_without_one_running(self):
        self.assertEqual(self.run_("--state"), {})
        self.assertEqual(self.run_("--hide"), "")
        for wrong in (["--what"], ["file:///etc/passwd"], ["--add"], ["https://a", "https://b"], ["--add", "x y"], ["--do"]):
            self.run_(*wrong, code=2)
        self.run_("--do", order={"do": "set", "dir": "~/there", "parallel": 3})
        self.assertEqual(json.loads((self.d / "config/siphon/siphon.json").read_text())["parallel"], 3)

    def test_one_runs_and_the_others_ask_it(self):
        p = self.start()
        self.assertTrue(self.run_("--state")["open"])
        self.assertEqual(self.run_("--add", "https://site/film"), {"id": 1})
        self.wait(lambda: self.run_("--state")["jobs"][0]["status"] == "done")
        self.wait(lambda: (self.d / "told").exists() and "Downloaded: Lecture on tides" in (self.d / "told").read_text())
        self.assertEqual(self.run_("--do", order={"do": "add", "url": "--exec=x"}, code=1), {"id": 0})
        self.assertIn("error", self.run_("--do", order={"do": "dance"}, code=1))
        self.run_("--do", order={"do": "add", "url": "https://site/slow"})
        self.wait(lambda: json.loads((self.d / "run/siphon.json").read_text())["jobs"][1]["pct"] == 0.4)
        self.run_("--toggle")
        self.assertFalse(self.run_("--state")["open"])                # closed, and what is fetched goes on
        self.assertIsNone(p.poll())
        self.run_("https://site/other")                               # a link: the window, nothing fetched
        s = self.run_("--state")
        self.assertEqual((s["open"], len(s["jobs"])), (True, 2))
        p.terminate()
        self.assertEqual(p.wait(10), 0)
        self.assertFalse((self.d / "run/siphon.json").exists())
        left = subprocess.run(["pgrep", "-f", f"{self.d}/bin/"], capture_output=True, text=True).stdout
        self.assertEqual(left, "")

    def test_without_a_window_and_closed_with_nothing_to_do(self):
        self.assertEqual(self.run_("--add", "https://site/film"), {"id": 1})      # it starts one, and ends
        self.wait(lambda: self.run_("--state").get("jobs", [{}])[0].get("status") == "done")
        self.assertFalse(self.run_("--state")["open"])
        pid = json.loads((self.d / "run/siphon.json").read_text())["pid"]
        self.assertTrue(Path(f"/proc/{pid}").exists())
        os.kill(pid, 15)
        self.wait(lambda: self.run_("--state") == {})
        self.assertEqual(self.run_("--add", "--", code=2), "")
        self.assertEqual(self.run_("--do", order={"do": "report", "key": "dragnet:1", "title": "p", "url": "https://a/p", "pct": 0.5, "status": "running"})["running"], 1)
        os.kill(json.loads((self.d / "run/siphon.json").read_text())["pid"], 15)
        self.wait(lambda: self.run_("--state") == {})

    def test_closed_empty_it_ends(self):
        p = self.start()
        self.run_("--hide")
        self.assertEqual(p.wait(10), 0)


if __name__ == "__main__":
    unittest.main()
