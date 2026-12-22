"""STRATA's record and window (window.cpp) and the program itself (its door, its command line), off the screen, in a home
and on a bus of their own."""
import json
import os
import signal
import subprocess
import tempfile
import time
import unittest
from datetime import date, timedelta
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TMP = tempfile.TemporaryDirectory(prefix="strata-test-", ignore_cleanup_errors=True)
OUT = Path(TMP.name)
DAY = str(date.today() - timedelta(days=3))
# the desktop, as STRATA asks it: qs -p ROOT ipc call strata ...
DESKTOP = """#!/bin/sh
shift 4
printf '%s\\n' "$*" >> "$HOME/asked"
[ "$1 $2" = "strata about" ] && cat "$HOME/about.json"
exit 0
"""


def home(name):
    d = OUT / name
    (d / "run").mkdir(parents=True)
    (d / "run").chmod(0o700)
    return d, {"PATH": "/usr/bin:/bin", "HOME": str(d), "LANG": "C.UTF-8", "XDG_CONFIG_HOME": f"{d}/config", "XDG_STATE_HOME": f"{d}/state", "XDG_DATA_HOME": f"{d}/data",
               "ZORIA_JOURNAL_DIR": f"{d}/words", "XDG_RUNTIME_DIR": f"{d}/run", "QT_QPA_PLATFORM": "offscreen", "DBUS_SESSION_BUS_ADDRESS": "unix:path=/nonexistent"}


def setUpModule():
    more = ({}, {"MAIN": "tests/window.cpp"}, {"NAME": "zoria-strata", "CXXFLAGS": "-DSTRATA_ZORIA"})
    jobs = [subprocess.Popen(["sh", str(ROOT / "build.sh"), str(OUT)], env={**os.environ, **m}, stdout=subprocess.DEVNULL) for m in more]
    assert all([j.wait() == 0 for j in jobs])


class Window(unittest.TestCase):
    def test_used_like_a_person_does(self):
        _, env = home("person")
        if os.environ.get("STRATA_PICTURES"):
            env["STRATA_PICTURES"] = os.environ["STRATA_PICTURES"]
        r = subprocess.run([OUT / "window"], env=env, capture_output=True, text=True, timeout=60)
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "good\n", ""))


class Program(unittest.TestCase):
    name = "strata"

    def setUp(self):
        self.d, self.env = home(self.id().rsplit(".", 1)[1])
        bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address=1", f"--address=unix:path={self.d}/bus"], env=self.env, stdout=subprocess.PIPE, text=True)
        self.addCleanup(lambda: (bus.kill(), bus.wait(), bus.stdout.close()))
        self.env["DBUS_SESSION_BUS_ADDRESS"] = bus.stdout.readline().strip()

    def run_(self, *a, code=0):
        r = subprocess.run([OUT / self.name, *a], env=self.env, capture_output=True, text=True, timeout=15)
        self.assertEqual(r.returncode, code, r)
        return json.loads(r.stdout) if r.stdout.startswith("{") else r.stdout

    def wait(self, what):
        for _ in range(100):
            if what():
                return
            time.sleep(0.05)
        self.fail("never happened")

    def start(self, *a):
        p = subprocess.Popen([OUT / self.name, *a], env=self.env)
        self.addCleanup(lambda: (p.kill(), p.wait()))
        self.wait(lambda: self.run_("--state"))
        return p

    def test_one_window_and_its_days(self):
        self.assertEqual(self.run_("--state"), {})
        self.assertEqual(self.run_("--hide"), "")                 # nothing is started to be hidden
        p = self.start(DAY)
        self.assertEqual(self.run_("--state")["day"], DAY)
        self.run_("--day", str(date.today()))
        self.assertEqual(self.run_("--state")["day"], str(date.today()))
        self.run_("--show")
        self.assertIsNone(p.poll())
        self.run_("--toggle")
        self.assertEqual(p.wait(10), 0)
        self.assertEqual(self.run_("--state"), {})

    def test_refuses_what_is_no_day_and_helps_without_a_screen(self):
        self.run_("tomorrow", code=2)
        self.run_("2026-13-40", code=2)
        self.env["QT_QPA_PLATFORM"] = "nothing"
        self.assertIn("strata", self.run_("--help"))

    def test_asked_to_end_it_ends_well(self):
        p = self.start()
        p.send_signal(signal.SIGTERM)
        self.assertEqual(p.wait(10), 0)

    def test_the_desktop_tells_it_what_it_keeps(self):
        self.name = "zoria-strata"
        shell = self.d / "shell"
        shell.mkdir()
        (shell / "shell.qml").touch()
        (self.d / "bin").mkdir()
        (self.d / "bin/qs").write_text(DESKTOP)
        (self.d / "bin/qs").chmod(0o755)
        at = int(time.mktime(date.today().timetuple())) * 1000 + 9 * 3600000
        (self.d / "about.json").write_text(json.dumps({"keeping": False, "songs": True, "nox": True, "entries": "/ignored/here", "events": [{"title": "Meeting", "place": "", "start": at, "end": at + 3600000, "allDay": False}]}))
        self.env.update(PATH=f"{self.d}/bin:/usr/bin:/bin", ZORIA_SHELL_ROOT=str(shell))
        self.start()
        self.wait(lambda: self.run_("--state")["events"] == 1)
        s = self.run_("--state")
        self.assertEqual((s["keeping"], s["songs"], s["entries"]), (False, True, f"{self.d}/words"))
        self.assertIn(f"strata about {date.today()}", (self.d / "asked").read_text())
        self.run_(DAY)
        self.wait(lambda: f"strata about {DAY}" in (self.d / "asked").read_text())
        self.assertEqual(self.run_("--state")["events"], 0)         # the meeting is today's


if __name__ == "__main__":
    unittest.main()
