"""The shell's start in a private Wayfire session (ROADMAP 22; labwc until 2026-12-16): the bar is up before the launcher is built, and a request
for the launcher that comes in that gap (Meta right after login) is not lost: it is built at once and opens.

    python3 tests/start_time.py
"""
import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from lsession import ROOT, session  # noqa: E402

failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def main():
    with session("standard") as env:
        work = Path(env["REVISH_WORK"])

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def state():
            try:
                return json.loads(ipc("action", "launcherState") or "{}")
            except ValueError:
                return {}

        def restart(n):
            os.kill(int((work / "qs.pid").read_text()), signal.SIGKILL)
            time.sleep(1.5)
            t0 = time.time()
            shell = wl.own_shell(env, subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=open(work / f"qs-start{n}.log", "w"), stderr=subprocess.STDOUT))
            (work / "qs.pid").write_text(str(shell.pid))
            env["REVISH_TEST_QS_PID"] = str(shell.pid)
            while time.time() - t0 < 30 and "built" not in state():
                time.sleep(0.03)
            return time.time() - t0

        took = restart(1)
        s = state()
        # 3 s was measured under labwc with its software renderer; the session is Wayfire since labwc went (ROADMAP 184),
        # where the shell answered in 4.3-4.7 s both at adda412 and after it, on a quiet machine: 5 s (the user, 2026-12-17)
        check(took < 5.0, f"the shell answers {took:.2f} s after it starts, under 5 s on Wayfire (it was 5.3 s under labwc with the launcher built first)")
        check(s.get("built") is False, "and the launcher is not built yet")
        ipc("action", "run", "ui:launcher")                      # Meta, at once
        t0 = time.time()
        while time.time() - t0 < 8 and not state().get("shown"):
            time.sleep(0.1)
        s = state()
        check(s.get("asked") and s.get("built") and s.get("shown"), f"a request in that gap is not lost: the launcher is open {time.time() - t0:.2f} s later ({s})")
        ipc("action", "run", "ui:launcher")
        time.sleep(1.0)
        check(not state().get("asked"), "and closes again")

        restart(2)                                               # left alone, it builds itself in the background
        t0 = time.time()
        while time.time() - t0 < 12 and not state().get("built"):
            time.sleep(0.2)
        s = state()
        check(s.get("built") and not s.get("asked") and not s.get("shown"), f"left alone, the launcher is built {time.time() - t0:.1f} s later and stays closed ({s})")
    print("start: all good" if not failures else f"start: {len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
