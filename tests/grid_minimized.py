#!/usr/bin/env python3
"""The grid of desktops (Super+G, Wayfire's expo) shows the minimised windows too: small, in a row at the foot of their
desktop (integrations/wayfire/zoria-deco/shelf.hpp). A click on one brings it back; put away, everything is as before; a
window that closes or comes back while the grid is open does no harm. The plugin is built for the installed Wayfire into
the test's own folder and runs in a private headless one, with stipc for the pointer.

    python3 tests/grid_minimized.py [PRESET]
"""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

PRESET = sys.argv[1] if len(sys.argv) > 1 else "GHOST"
COLOURS = {"zt-green": "18a030", "zt-blue": "1830c0", "zt-cyan": "10b0b0"}       # GHOST's wallpaper has neon signs in red


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    shots = ROOT / ".work/shots"
    shots.mkdir(parents=True, exist_ok=True)
    plugin = Path(tempfile.mkdtemp(prefix="zoria-grid-"))
    subprocess.run(["sh", str(ROOT / "scripts/build-wayfire-deco.sh"), str(plugin)], check=True, stdout=subprocess.DEVNULL)
    os.environ["ZORIA_DECO_SO"] = str(plugin / "zoria-deco.so")
    clients = {}
    with session(PRESET, extra={"config.crtEffects": False}, plugins_extra=("stipc",)) as env:
        def wf(method, data=None):
            r = subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method, json.dumps(data or {})], env=env, capture_output=True, text=True)
            return json.loads(r.stdout or "{}")

        def windows():
            v = wf("window-rules/list-views")
            v = v if isinstance(v, list) else v.get("views", [])
            return {w["app-id"]: w for w in v if w.get("app-id", "").startswith("zt-") and w.get("mapped")}

        def start(app):
            clients[app] = subprocess.Popen(["foot", "-c", "/dev/null", "-a", app, "-o", f"colors-dark.background={COLOURS[app]}", "sleep", "300"],
                                            env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            for _ in range(50):
                if app in windows():
                    return
                time.sleep(0.2)

        def seen(name):
            """For each colour: how many pixels (one in seven looked at) and their middle."""
            f = shots / f"grid-minimized-{name}.ppm"
            subprocess.run(["grim", "-t", "ppm", str(f)], env=env, check=True)
            head = f.read_bytes().split(b"\n", 3)
            w, px = int(head[1].split()[0]), head[3]
            at = {a: [] for a in COLOURS}
            for i in range(0, len(px) // 3, 7):
                r, g, b = px[i * 3:i * 3 + 3]
                kind = ("zt-blue" if b > 60 and b > 2 * max(r, g) else "zt-green" if g > 60 and g > 2 * max(r, b)
                        else "zt-cyan" if min(g, b) > 60 and min(g, b) > 2 * r else None)
                if kind:
                    at[kind].append((i % w, i // w))
            return {a: (len(p), (sum(x for x, _ in p) // len(p), sum(y for _, y in p) // len(p)) if p else None) for a, p in at.items()}

        def minimise(app, state=True):
            wf("wm-actions/set-minimized", {"view_id": windows()[app]["id"], "state": state})
            time.sleep(0.8)

        def grid():
            wf("expo/toggle")
            time.sleep(1.4)

        def click(at):
            wf("stipc/move_cursor", {"x": at[0], "y": at[1]})
            time.sleep(0.3)
            for mode in ("press", "release"):
                wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": mode})
                time.sleep(0.1)
            time.sleep(1.8)

        try:
            for app in ("zt-cyan", "zt-blue", "zt-green"):
                start(app)
            check(len(windows()) == 3, "three windows")
            wf("vswitch/set-workspace", {"x": 1, "y": 0, "output-id": windows()["zt-cyan"]["output-id"], "view-id": windows()["zt-cyan"]["id"]})
            time.sleep(1.5)
            wf("vswitch/set-workspace", {"x": 0, "y": 0, "output-id": windows()["zt-green"]["output-id"]})
            time.sleep(1.5)
            minimise("zt-cyan")
            minimise("zt-blue")
            before = seen("before")
            check(before["zt-green"][0] > 1000 and before["zt-blue"][0] < 60 and before["zt-cyan"][0] < 60, f"two are minimised, on two desktops {before}")
            grid()
            up = seen("open")
            check(up["zt-blue"][0] > 40 and up["zt-cyan"][0] > 40, f"the grid shows both, small {up}")
            check(bool(up["zt-blue"][1] and up["zt-cyan"][1]) and up["zt-blue"][1][0] < 640 < up["zt-cyan"][1][0], "each on its own desktop")
            grid()
            after = seen("closed")
            check(after["zt-blue"][0] < 60 and after["zt-green"][0] > 1000 and windows()["zt-blue"]["minimized"], "put away, they are minimised as before")
            for _ in range(12):                                       # opened and closed in the middle of its own animation
                wf("expo/toggle")
                time.sleep(0.12)
            time.sleep(1.5)
            check(seen("quick")["zt-blue"][0] < 60 and len(windows()) == 3, "twelve quick turns leave nothing behind")
            grid()
            minimise("zt-blue", False)                                # brought back from elsewhere while the grid is open
            minimise("zt-blue")
            clients["zt-cyan"].terminate()                            # and one closes
            time.sleep(1)
            grid()
            check(set(windows()) == {"zt-blue", "zt-green"} and seen("changed")["zt-blue"][0] < 60, "one restored and one closed meanwhile: no harm")
            grid()
            at = seen("again")["zt-blue"][1]
            click(at or (5, 5))
            check(bool(at) and not windows()["zt-blue"]["minimized"] and seen("clicked")["zt-blue"][0] > 1000, "a click on one brings it back")
        finally:
            for c in clients.values():
                c.terminate()
    print("PASS" if not fails else f"FAIL: {len(fails)}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
