#!/usr/bin/env python3
"""The dock's "dodge" mode in a private Wayfire session (modules/dock/Dock.qml, services/WayfireWindows.qml): it steps
aside for a window that reaches it and for nothing else. It used to hide as soon as any window had the focus.

  tests/dock_dodge.py
"""
import json
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from shots import ROOT  # noqa: E402

FAIL = []
SHOTS = ROOT / ".work/shots"


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        FAIL.append(what)


def main():
    from wsession import session
    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("porcelain", extra={"config.dockVisibility": "dodge"}) as env:
        def wf(method, data=None):
            r = subprocess.run([str(ROOT / "bin/revish-helper"), "wf", method] + ([json.dumps(data)] if data is not None else []),
                               env=env, capture_output=True, text=True)
            return json.loads(r.stdout or "null")

        def shown():
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "dockShown"], env=env, capture_output=True, text=True).stdout.strip() == "true"

        def wait(want, secs=8):
            t0 = time.time()
            while time.time() - t0 < secs:
                if shown() == want:
                    return True
                time.sleep(0.3)
            return shown() == want

        def view():
            return next((v for v in wf("window-rules/list-views") or [] if v.get("app-id") == "foot"), None)

        def place(x, y, w, h):
            wf("window-rules/configure-view", {"id": view()["id"], "geometry": {"x": x, "y": y, "width": w, "height": h}})

        time.sleep(2)
        check(wait(True), "an empty desktop: the dock is there")
        subprocess.Popen(["foot", "-T", "small"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        t0 = time.time()
        while not view() and time.time() - t0 < 15:
            time.sleep(0.3)
        place(100, 80, 500, 300)
        time.sleep(1.5)
        check(wait(True), "a focused window that does not reach it: the dock stays")
        subprocess.run(["grim", str(SHOTS / "dodge-clear.png")], env=env, check=True)
        place(100, 300, 1000, 420)                          # down over the dock
        check(wait(False), "the window moved over it: the dock steps aside")
        subprocess.run(["grim", str(SHOTS / "dodge-covered.png")], env=env, check=True)
        place(100, 80, 500, 300)
        check(wait(True), "moved away again: the dock is back")
    print("dock dodge: all good" if not FAIL else f"dock dodge: {len(FAIL)} failed")
    return 1 if FAIL else 0


if __name__ == "__main__":
    sys.exit(main())
