#!/usr/bin/env python3
"""Every bar popup opens under its own button and shuts again, in private Wayfire sessions (its stipc plugin gives the test a pointer); nothing reaches your desktop.

    python3 tests/bar_popups.py [preset ...]

Going straight from one button to the next has to show the next popup (it used to light the button and draw nothing), and a
click on the bare desktop has to shut the open one. The pictures land in tests/out/popup-<preset>-<name>.png.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402

SHOTS = ROOT / "tests/out"
NAMES = ("calendar", "net", "bt", "audio", "battery", "shot", "panels")
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def focused(env):
    out = subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", "window-rules/get-focused-view"], env=env, capture_output=True, text=True).stdout
    try:
        return json.loads(out)["info"]["title"]
    except (ValueError, KeyError, TypeError):
        return ""


def case(preset):
    from PIL import Image, ImageChops
    from wsession import session
    with session(preset, plugins_extra=("stipc",), env_extra={"TZ": "UTC"}) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def wf(method, data):
            subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method, json.dumps(data)], env=env, capture_output=True, text=True)

        def click(x, y):
            wf("stipc/move_cursor", {"x": x, "y": y})
            time.sleep(0.4)
            for mode in ("press", "release"):
                wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": mode})
                time.sleep(0.08)

        def shot(tag):
            p = SHOTS / f"popup-{preset}-{tag}.png"
            subprocess.run(["grim", str(p)], env=env, check=True)
            return Image.open(p).convert("RGB")

        time.sleep(5)
        wf("stipc/move_cursor", {"x": 60, "y": 400})
        time.sleep(0.5)
        base = shot("closed")

        def drawn(im, a):
            """the box of what is new on the screen, the bar's own strip left out"""
            strip = 60
            top = 0 if a["position"] == "bottom" else strip
            box = (0, top, base.width, base.height - (strip if a["position"] == "bottom" else 0))
            d = ImageChops.difference(im.crop(box), base.crop(box)).point(lambda v: 255 if v > 12 else 0).convert("L").point(lambda v: 255 if v else 0)
            # a popup is a block: a column counts when a good part of it changed (rain and the clock's seconds do not)
            cols = [x for x in range(0, d.width, 4) if sum(1 for v in d.crop((x, 0, x + 1, d.height)).tobytes() if v) > 60]
            return (cols[0], cols[-1]) if len(cols) > 40 else None

        here = []
        for name in NAMES:                       # from one straight to the next: the one before is still open
            try:
                a = json.loads(ipc("bar", "anchor", name))
            except ValueError:
                a = {}
            if "x" not in a:
                continue                         # this preset's bar has no such button
            side = (base.width - a["barWidth"]) / 2
            y = a["y"] if a["position"] != "bottom" else base.height - a["barHeight"] - side + a["y"]
            at = (side + a["x"] + a["w"] / 2, y + a["h"] / 2 + (side if a["position"] != "bottom" else 0))
            click(*at)
            time.sleep(1.6)
            box = drawn(shot(name), a)
            check(ipc("bar", "current") == name and box is not None, f"{preset}: {name} opens after {here[-1][0] if here else 'nothing'} (drawn at {box})")
            here.append((name, at, a))
        check(len(here) >= 4, f"{preset}: the bar says where its buttons are ({[h[0] for h in here]})")
        name, at, a = here[-1]
        click(60, 400)
        time.sleep(1)
        check(ipc("bar", "current") == "" and drawn(shot("shut"), a) is None, f"{preset}: a click on the bare desktop shuts {name}")
        name, at, a = here[1]
        click(*at)
        time.sleep(1.4)
        opened = ipc("bar", "current")
        click(*at)
        time.sleep(1)
        check(opened == name and ipc("bar", "current") == "", f"{preset}: a second click on its button shuts {name}")
        click(*at)
        time.sleep(1.4)
        opened = ipc("bar", "current")
        for down in (True, False):
            wf("stipc/feed_key", {"key": "KEY_ESC", "state": down})
            time.sleep(0.1)
        time.sleep(0.8)
        check(opened == name and ipc("bar", "current") == "", f"{preset}: Esc shuts {name}")
        # over another program's window: a click in it shuts the popup, and the keyboard is that window's again
        window = subprocess.Popen(["alacritty", "-T", "under", "-e", "sleep", "60"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            time.sleep(3)
            before = focused(env)
            click(*at)
            time.sleep(1.4)
            opened = ipc("bar", "current")
            click(300, 400)
            time.sleep(1)
            check(opened == name and ipc("bar", "current") == "", f"{preset}: a click in another window shuts {name}")
            check(before == focused(env) == "under", f"{preset}: the keyboard is that window's again ({before} -> {focused(env)})")
        finally:
            window.terminate()
            window.wait(8)


SHOTS.mkdir(parents=True, exist_ok=True)
for p in sys.argv[1:] or ("standard", "ghost", "porcelain"):
    case(p)
print(f"{len(fails)} failed" if fails else "all good")
sys.exit(1 if fails else 0)
