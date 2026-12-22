#!/usr/bin/env python3
"""The window overview (Super+W, Wayfire's scale) shows the minimised windows of the desktop too, dimmed, and a click on
one brings it back; put away without a click it leaves them minimised. In a private headless Wayfire with the generated wayfire.ini.

    python3 tests/overview_minimized.py [PRESET]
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
BLUE, GREEN = "1830c0", "18a030"          # not red: GHOST's wallpaper has neon signs of that


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    shots = ROOT / ".work/shots"
    shots.mkdir(parents=True, exist_ok=True)
    clients = []
    with session(PRESET, extra={"config.crtEffects": False}, plugins_extra=("stipc",)) as env:
        def wf(method, data=None):
            out = subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method, json.dumps(data or {})], env=env, capture_output=True, text=True).stdout
            return json.loads(out or "{}")

        def windows():
            v = wf("window-rules/list-views")
            v = v if isinstance(v, list) else v.get("views", [])
            return {w["app-id"]: w for w in v if w.get("app-id", "").startswith("zt-")}

        def colours(name):
            """How many pixels are mostly blue and mostly green, and where the middle of the blue ones is."""
            f = shots / f"overview-minimized-{name}.ppm"
            subprocess.run(["grim", "-t", "ppm", str(f)], env=env, check=True)
            raw = f.read_bytes()
            head = raw.split(b"\n", 3)
            w, _ = map(int, head[1].split())
            px = head[3]
            blue, green = [], 0
            for i in range(0, len(px) // 3, 7):
                r, g, b = px[i * 3:i * 3 + 3]
                if b > 45 and b > 2 * max(r, g):
                    blue.append((i % w, i // w))
                elif g > 45 and g > 2 * max(r, b):
                    green += 1
            mid = (sum(x for x, _ in blue) // len(blue), sum(y for _, y in blue) // len(blue)) if blue else None
            return len(blue), green, mid

        try:
            for app, colour in (("zt-blue", BLUE), ("zt-green", GREEN)):
                clients.append(subprocess.Popen(["foot", "-c", "/dev/null", "-a", app, "-o", f"colors-dark.background={colour}",
                                                 "sleep", "300"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
            for _ in range(50):
                if len(windows()) == 2:
                    break
                time.sleep(0.2)
            check(len(windows()) == 2, "two windows")
            time.sleep(1)
            wf("wm-actions/set-minimized", {"view_id": windows()["zt-blue"]["id"], "state": True})
            time.sleep(1)
            check(windows()["zt-blue"]["minimized"], "the blue one is minimised")
            check(colours("before")[0] < 200, "and not to be seen")
            wf("scale/toggle")
            time.sleep(1.8)
            blue, green, _ = colours("open")
            check(blue > 1000 and green > 1000, f"the overview shows both ({blue} blue, {green} green)")
            wf("scale/toggle")
            time.sleep(1.8)
            check(windows()["zt-blue"]["minimized"] and colours("closed")[0] < 200, "put away, the blue one is minimised as before")
            wf("scale/toggle")
            time.sleep(1.8)
            mid = colours("again")[2]
            if mid:
                wf("stipc/move_cursor", {"x": mid[0], "y": mid[1]})
                time.sleep(0.3)
                for mode in ("press", "release"):
                    wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": mode})
                    time.sleep(0.1)
            time.sleep(1.8)
            check(bool(mid) and not windows()["zt-blue"]["minimized"] and colours("clicked")[0] > 1000, "a click on it brings it back")
        finally:
            for c in clients:
                c.terminate()
    print("PASS" if not fails else f"FAIL: {len(fails)}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
