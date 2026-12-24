#!/usr/bin/env python3
"""Edit Desktop: blocks of a panel carried away and let go as fast as the pointer can, many times over. A panel builds its
blocks anew at every change, and an item destroyed while Qt draws its picture took the whole shell down (2026-12-24).

    python3 tests/edit_grab_storm.py [PRESET]
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

PRESET = sys.argv[1] if len(sys.argv) > 1 else "GHOST"


def main():
    with session(PRESET, plugins_extra=("stipc",), ini_extra="[output:HEADLESS-1]\nmode = 1920x1080\n") as env:
        def call(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "desk", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def wf(method, data):
            subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method, json.dumps(data)], env=env, capture_output=True, text=True, timeout=20)

        time.sleep(2)
        call("edit")
        call("addPanel", "left")
        time.sleep(1.2)
        rounds, moved, base = 0, 0, json.loads(call("state"))["undo"]
        end = time.time() + 40
        while time.time() < end:
            s = json.loads(call("blocks", "p1") or "null")
            if not s:
                print(f"FAIL the shell is gone or began anew after {rounds} drags")
                return 1
            b = [x for x in s["blocks"] if x["name"] not in ("separator", "spacer")][rounds % 3]
            before = [x["name"] for x in s["blocks"]]
            wf("stipc/move_cursor", {"x": b["x"] + b["w"] / 2, "y": b["y"] + b["h"] / 2})
            wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": "press"})
            wf("stipc/move_cursor", {"x": b["x"] + b["w"] / 2 + 30, "y": b["y"] + 60})
            wf("stipc/move_cursor", {"x": 700, "y": 400})
            wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": "release"})
            time.sleep(0.05 * (rounds % 4))
            after = json.loads(call("blocks", "p1") or "null")
            moved += bool(after) and [x["name"] for x in after["blocks"]] != before
            if json.loads(call("state"))["undo"] > base:           # let go and written: back to where it was
                call("undo")
            rounds += 1
        state = json.loads(call("state") or "{}")
        ok = state.get("editing") and moved > rounds / 3
        print(("ok   " if ok else "FAIL ") + f"{rounds} drags one after another, {moved} seen taken off at once, still editing: {state.get('editing')}")
    print("PASS" if ok else "1 failed")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
