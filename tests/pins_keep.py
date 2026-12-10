#!/usr/bin/env python3
"""Your pins are yours, whatever the look (ROADMAP 68), in a private labwc session: two applications are pinned, the
preset is changed to one with another launcher, one is unpinned there, the first preset comes back, and the pin that
is left, in its place among the others, is still there after the shell starts again.

    python3 tests/pins_keep.py
"""
import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

A, B = "revish-test-alpha", "revish-test-beta"


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    with session("STANDARD") as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def pins():
            for _ in range(20):                      # a preset switch reloads the shell: wait until it answers again
                try:
                    return json.loads(ipc("get", "config.dockPins"))
                except ValueError:
                    time.sleep(0.5)
            return None

        def look():
            return ipc("get", "config.presetName").strip('"')

        def switch(name):
            ipc("preset", name)
            for _ in range(30):
                time.sleep(0.5)
                if look() == name:
                    break
            time.sleep(2)

        time.sleep(5)
        start = pins()
        check(isinstance(start, list), f"the pins can be read ({start})")
        start = start or []
        ipc("pin", A)
        time.sleep(0.4)
        ipc("pin", B)
        time.sleep(1.5)
        check(pins() == start + [A, B], f"two applications pinned, in order ({pins()})")

        switch("LOOKING GLASS")
        check(look() == "LOOKING GLASS", f"another look, another launcher ({look()})")
        check(pins() == start + [A, B], f"the pins came along ({pins()})")
        ipc("pin", A)                                # the IPC toggles: A is unpinned there
        time.sleep(1.5)
        check(pins() == start + [B], f"one unpinned under the other look ({pins()})")

        switch("STANDARD")
        check(look() == "STANDARD", f"back to the first look ({look()})")
        check(pins() == start + [B], f"the one left is still pinned, in its place ({pins()})")

        # the test's own shell ends (by its pid, never by the configuration's name: that is the user's shell too) and
        # another starts in its place; the IPC follows it (tests/bin/qs reads REVISH_TEST_QS_PID)
        os.kill(int(env["REVISH_TEST_QS_PID"]), signal.SIGTERM)
        time.sleep(2)
        log = open(Path(env["REVISH_WORK"]) / "shell-again.log", "w")
        again = subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=log, stderr=subprocess.STDOUT)
        env["REVISH_TEST_QS_PID"] = str(again.pid)
        try:
            time.sleep(8)
            check(pins() == start + [B], f"and after the shell starts again ({pins()})")
        finally:
            again.terminate()
            try:
                again.wait(timeout=10)
            except subprocess.TimeoutExpired:
                again.kill()

    print("pins: all good" if not fails else f"pins: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
