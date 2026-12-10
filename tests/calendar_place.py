#!/usr/bin/env python3
"""The calendar opens at the clock (ROADMAP 52), in private Wayfire sessions (its stipc plugin gives the test a pointer); nothing reaches your desktop.

    python3 tests/calendar_place.py

For the clock at the end of the bar, in its middle, and with the bar at the top of the screen: the clock is clicked, the part of the screen that changed is the popup, and it must sit against the bar with the clock's middle
inside its width (or, where the clock is at the screen's edge, flush with that edge).
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402

SHOTS = ROOT / "tests/out"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def case(preset, name, settings=()):
    from PIL import Image, ImageChops
    from wsession import session
    with session("standard", plugins_extra=("stipc",)) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def wf(method, data):
            subprocess.run([str(ROOT / "bin/revish-helper"), "wf", method, json.dumps(data)], env=env, capture_output=True, text=True)

        def shot(tag):
            p = SHOTS / f"calendar-{name}-{tag}.png"
            subprocess.run(["grim", str(p)], env=env, check=True)
            return Image.open(p).convert("RGB")

        time.sleep(4)
        if preset != "STANDARD":
            ipc("action", "preset", preset)
            time.sleep(4)
        for key, value in settings:
            ipc("action", "setting", key, value)
        time.sleep(3.0 if settings else 0)
        try:
            a = json.loads(ipc("bar", "anchor", "calendar"))
        except ValueError:
            a = {}
        check(bool(a), f"{name}: the bar says where its clock is ({a})")
        if not a:
            return
        wf("stipc/move_cursor", {"x": 300, "y": 300})
        time.sleep(0.8)
        before = shot("closed")
        side = (before.width - a["barWidth"]) / 2             # the bar's own margin, the same on every side
        x = side + a["x"] + a["w"] / 2
        y = (before.height - side - a["barHeight"] if a["position"] == "bottom" else side) + a["y"] + a["h"] / 2
        wf("stipc/move_cursor", {"x": x, "y": y})
        time.sleep(0.5)
        wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": "full"})
        time.sleep(2.0)
        check(ipc("bar", "current") == "calendar", f"{name}: a click on the clock opens the calendar")
        wf("stipc/move_cursor", {"x": 300, "y": 300})
        time.sleep(1.0)
        after = shot("open")
        # what changed away from the bar is the popup (the clock itself lights up under the click)
        diff = ImageChops.difference(before, after).convert("L").point(lambda v: 255 if v > 2 else 0)
        bar_top = before.height - side - a["barHeight"] if a["position"] == "bottom" else 0
        bar_bottom = before.height if a["position"] == "bottom" else side + a["barHeight"]
        from PIL import ImageDraw
        ImageDraw.Draw(diff).rectangle([0, bar_top, before.width, bar_bottom], fill=0)
        box = diff.getbbox()
        check(box is not None, f"{name}: and it is on the screen")
        if box is None:
            return
        left, top, right, bottom = box
        inside = left - 4 <= x <= right + 4
        flush = (x > right and before.width - right <= 28) or (x < left and left <= 28)
        check(inside or flush, f"{name}: the calendar is at the clock (clock's middle at {x:.0f}, calendar {left}..{right} of {before.width})")
        # the same small gap to the bar as it is drawn that every bar popup keeps (components/PopupPlacement.qml)
        window_top = before.height - side - a["barHeight"] if a["position"] == "bottom" else side
        drawn_top, drawn_bottom = window_top + a["frameY"], window_top + a["frameY"] + a["frameHeight"]
        gap = drawn_top - bottom if a["position"] == "bottom" else top - drawn_bottom
        check(3 <= gap <= 16, f"{name}: with a small gap to the bar ({gap:.0f} px; the bar is drawn at {drawn_top:.0f}..{drawn_bottom:.0f}, the calendar at {top}..{bottom})")


def main():
    SHOTS.mkdir(parents=True, exist_ok=True)
    case("STANDARD", "end")
    case("LOOKING GLASS", "middle")
    case("STANDARD", "top", (("config.barPosition", "top"),))
    print("calendar place: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
