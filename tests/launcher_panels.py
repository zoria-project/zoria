#!/usr/bin/env python3
"""A panel picked in a launcher opens, and picking it again brings it forward instead of closing it (ROADMAP 67), in a
private labwc session, by the keyboard: the launcher's ordinary search finds a panel by its name (no ":" needed), Enter
opens it, and the same again leaves it open. The ":" list does the same.

    python3 tests/launcher_panels.py
"""
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    with session("HALCYON") as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def is_open(key):
            return ipc("panel", "isOpen", key) == "true"

        def pick(text):
            ipc("action", "run", "ui:launcher")
            time.sleep(1.5)
            subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-d", "40", text, "-s", "700", "-k", "Return"], env=env, capture_output=True)
            time.sleep(2.5)

        time.sleep(5)
        check(not is_open("timer"), "the timer panel is closed to start with")
        pick("hourglass")
        check(is_open("timer"), "its name typed into the launcher and Enter: it opens")
        pick("hourglass")
        check(is_open("timer"), "picked again: it stays (brought forward, not closed)")
        ipc("panel", "minimize", "timer")
        time.sleep(1)
        pick(":hourglass")
        check(is_open("timer"), "from the \":\" list, when it was put away: open")
        check(not is_open("notes"), "another panel is still closed")
        pick("scribe")
        check(is_open("notes"), "that one opens by its name too")

    print("launcher panels: all good" if not fails else f"launcher panels: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
