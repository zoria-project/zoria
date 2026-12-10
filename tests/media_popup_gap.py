#!/usr/bin/env python3
"""The player that slides out of the bar's ticker does not touch the bar (the user, 2026-12-10), in private Wayfire
sessions; nothing reaches your desktop or sound card.

    python3 tests/media_popup_gap.py

With the bar at the bottom and at the top: a stub player plays, the popup is opened, and between the popup and the bar
as it is drawn there must be a small gap: a few pixels, not none and not a hole.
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


def case(name, settings=()):
    from PIL import Image, ImageChops, ImageDraw
    from wsession import session
    with session("standard") as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def shot(tag):
            p = SHOTS / f"mediapopup-{name}-{tag}.png"
            subprocess.run(["grim", str(p)], env=env, check=True)
            return Image.open(p).convert("RGB")

        time.sleep(4)
        for key, value in settings:
            ipc("action", "setting", key, value)
        stub = subprocess.Popen([sys.executable, str(ROOT / "tests/mpris_stub.py"), "/nowhere/song.flac", "Quiet song"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        end = time.time() + 20
        while time.time() < end and "Stub Player" not in ipc("media", "state"):
            time.sleep(0.5)
        time.sleep(3)
        a = json.loads(ipc("bar", "anchor", "calendar") or "{}")
        before = shot("closed")
        ipc("media", "popup")
        time.sleep(4)
        after = shot("open")
        stub.terminate()
        side = (before.width - a["barWidth"]) / 2
        bottom_bar = a["position"] == "bottom"
        window_top = before.height - side - a["barHeight"] if bottom_bar else side
        bar_top, bar_bottom = window_top + a["frameY"], window_top + a["frameY"] + a["frameHeight"]
        diff = ImageChops.difference(before, after).convert("L").point(lambda v: 255 if v > 2 else 0)
        ImageDraw.Draw(diff).rectangle([0, bar_top, before.width, bar_bottom], fill=0)      # the ticker itself lights up
        box = diff.getbbox()
        check(box is not None, f"{name}: the player slides out")
        if box is None:
            return
        gap = bar_top - box[3] if bottom_bar else box[1] - bar_bottom
        check(3 <= gap <= 16, f"{name}: a small gap between it and the bar ({gap:.0f} px; the bar is drawn at {bar_top:.0f}..{bar_bottom:.0f}, the player at {box[1]}..{box[3]})")


def main():
    SHOTS.mkdir(parents=True, exist_ok=True)
    case("bottom")
    case("top", (("config.barPosition", "top"),))
    print("media popup gap: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
