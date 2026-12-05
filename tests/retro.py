#!/usr/bin/env python3
"""The retro surfaces in a private session (PRESETS 12.8, 13.8, 14.8): Workbench drawers, the Preferences window, the Task List
and the column browser.

    python3 tests/retro.py [--shots DIR]

Each check drives the shell over IPC (and, for the browser, the keyboard) and reads colours from a screenshot.
"""
import argparse
import re
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from hsession import session  # noqa: E402
from shots import ROOT  # noqa: E402


def call(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *args], env=env, capture_output=True, text=True).stdout.strip()


def grim(env, path):
    subprocess.run(["grim", str(path)], env=env, check=True)
    return Image.open(path).convert("RGB")


def theme(preset, key):
    """A colour of a built-in preset (presets/<file>.json) as an (r, g, b) tuple: the checks follow the preset's own look."""
    import json
    h = json.loads((ROOT / "presets" / f"{preset}.json").read_text())["values"]["theme." + key].lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def count(im, rgb, tol=6, box=None):
    im = im.crop(box) if box else im
    px = im.get_flattened_data() if hasattr(im, "get_flattened_data") else im.getdata()
    return sum(1 for p in px if all(abs(p[i] - rgb[i]) <= tol for i in range(3)))


def namespaces(env):
    out = subprocess.run(["hyprctl", "layers"], env=env, capture_output=True, text=True).stdout
    return re.findall(r"namespace: ([^,\s]+)", out)


def keys(env, *names):
    args = ["wtype", "-k", "Shift_L"]                 # the first key of a wtype call is lost
    for n in names:
        args += ["-s", "250", "-k", n]
    subprocess.run(args, env=env, capture_output=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--shots", default="")
    a = ap.parse_args()
    out = Path(a.shots) if a.shots else ROOT / ".work/retro"
    out.mkdir(parents=True, exist_ok=True)
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    with session("DRAWERS") as env:
        wl.move_cursor(env, 1279, 719)
        call(env, "action", "run", "ui:launcher")
        time.sleep(2)
        closed = grim(env, out / "amiga-closed.png")
        check(count(closed, (0x66, 0x88, 0xBB)) < 200, "no drawer window is open to start with")
        call(env, "launcher", "drawer", "favorites")
        time.sleep(1.5)
        call(env, "launcher", "drawer", "games")
        time.sleep(1.5)
        im = grim(env, out / "amiga-drawers.png")
        blue = count(im, (0x66, 0x88, 0xBB))
        check(blue > 3000, f"the front drawer has the Workbench-blue title bar ({blue} px)")
        grey = count(im, (0xAA, 0xAA, 0xAA), box=(330, 280, 700, 300))
        check(grey > 200, f"the drawer behind keeps an inactive title bar ({grey} px)")
        call(env, "launcher", "apps", "false")

    with session("SLAB WORKSPACE") as env:
        wl.move_cursor(env, 1279, 719)
        call(env, "action", "run", "ui:control")
        time.sleep(2)
        check("revish-sidebar" in namespaces(env), "CONTROL opens the Preferences window")
        first = grim(env, out / "next-prefs-0.png")
        check(count(first, theme("slab-workspace", "bgAlt"), box=(380, 240, 900, 450)) > 40000, "the pane is a well in the preset's own colour")
        call(env, "control", "pane", "1")
        time.sleep(1.5)
        second = grim(env, out / "next-prefs-1.png")
        diff = sum(1 for p, q in zip(first.crop((380, 130, 900, 460)).getdata(), second.crop((380, 130, 900, 460)).getdata()) if p != q)
        check(diff > 500, f"choosing another pane changes the window ({diff} px)")
        call(env, "action", "run", "ui:control")
        call(env, "action", "run", "ui:launcher")
        time.sleep(2)
        before = grim(env, out / "next-browser-0.png")
        keys(env, "Down", "Down", "Right", "Down")
        time.sleep(1.5)
        after = grim(env, out / "next-browser-1.png")
        box = (18, 135, 534, 157)                         # the path line
        diff = sum(1 for p, q in zip(before.crop(box).getdata(), after.crop(box).getdata()) if p != q)
        check(diff > 100, f"the arrow keys move through the columns and the path changes ({diff} px)")
        check(count(after, theme("slab-workspace", "accent"), box=(182, 245, 342, 275)) > 800, "the selection in the second column is lit")

    with session("PROGMAN") as env:
        wl.move_cursor(env, 1279, 719)
        call(env, "action", "run", "ui:tasklist")
        time.sleep(1.5)
        check("revish-tasklist" in namespaces(env), "the Task List dialog opens")
        im = grim(env, out / "win31-tasklist.png")
        title = count(im, theme("progman", "accent"))
        check(title > 4000, f"it has the indigo title bar ({title} px)")
        call(env, "action", "run", "ui:tasklist")
        time.sleep(1)
        check("revish-tasklist" not in namespaces(env), "it closes again")

    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
