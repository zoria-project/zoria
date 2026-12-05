#!/usr/bin/env python3
"""Glass on Wayfire behind the bar and its popups (ROADMAP 8), in a private Wayfire session (tests/wsession.py).

    python3 tests/popup_blur.py

A wallpaper of thin black and white stripes shows what is blurred: under the SKY GLASS taskbar the stripes melt into one
grey (Wayfire's blur plugin, matched by the layer namespace). A popup of the bar is a separate xdg popup that Wayfire
0.11 blurs under no rule, so its glass rim is drawn solid there instead (GlassFrame.opaqueRim): no stripes show
through it either. The clock is clicked with Wayfire's stipc plugin, since a popup needs real input to take its grab.
Picture: .work/shots/popup-blur.png.
"""
import importlib.util
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"


def spread(im, y, x0, x1):
    row = [im.getpixel((x, y))[0] for x in range(x0, x1)]
    return max(row) - min(row)


def main():
    from PIL import Image, ImageDraw
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    stripes = SHOTS / "stripes.png"
    im = Image.new("RGB", (1280, 720), "black")
    draw = ImageDraw.Draw(im)
    for x in range(0, 1280, 8):
        draw.rectangle([x, 0, x + 3, 720], fill="white")
    im.save(stripes)
    import privatewl

    def qs(env, *args):
        return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *args], env=env, capture_output=True, text=True).stdout.strip()

    with session("SKY GLASS", plugins_extra=("stipc",)) as env:
        time.sleep(3)
        qs(env, "wall", "set", str(stripes))
        time.sleep(3)
        privatewl.wayfire_call(env, "stipc/move_cursor", {"x": 1235, "y": 694})          # the clock
        privatewl.wayfire_call(env, "stipc/feed_button", {"combo": "BTN_LEFT", "mode": "full"})
        time.sleep(2)
        check(qs(env, "bar", "current") == "calendar", "a click on the clock opens the calendar popup")
        views = json.loads(subprocess.run([str(ROOT / "bin/revish-helper"), "wf", "window-rules/list-views"], env=env,
                                          capture_output=True, text=True).stdout or "[]")
        popup = next((v for v in views if v["type"] == "unmanaged" and v["geometry"]["width"] > 50), None)
        check(popup is not None and popup["app-id"] == "", "the popup is an unmanaged view without an app id (no blur rule can name it)")
        out = SHOTS / "popup-blur.png"
        subprocess.run(["grim", str(out)], env=env)
        shot = Image.open(out).convert("RGB")
        check(spread(shot, 300, 100, 140) > 200, "the stripes are sharp on the bare desktop")
        check(spread(shot, 690, 400, 440) < 12, "and melt into one grey under the glass taskbar (blurred)")
        if popup:
            g = popup["geometry"]
            y = int(g["y"]) + 3                      # inside the rim, above the popup's body
            check(spread(shot, y, int(g["x"]) + 50, int(g["x"]) + 90) < 12, "the popup's rim shows no stripes (solid on Wayfire)")
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
