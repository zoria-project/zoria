#!/usr/bin/env python3
"""IBM 3270 and MS-DOS in a private headless Hyprland (PRESETS 4.13, 5.13).

    python3 tests/textmode.py [--shots DIR]

Checks, from layer geometry and screenshots: the bars are whole rows of the font cell (and sit where the doc puts them),
the DOS screen holds only VGA colours and the 3270 screen only its green set, the numbered launcher does not filter on
digits, the dot-leader CONTROL form opens, and the DOS key bar lists apps.
"""
import argparse
import re
import subprocess
import sys
import time
from collections import Counter
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from hsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

VGA = {"#000000", "#0000aa", "#00aa00", "#00aaaa", "#aa0000", "#aa00aa", "#aa5500", "#aaaaaa",
       "#555555", "#5555ff", "#55ff55", "#55ffff", "#ff5555", "#ff55ff", "#ffff55", "#ffffff"}
GREENS = {"#000000", "#33ff33", "#0a1f0a", "#1f8f1f", "#1fa01f", "#b8ffb8", "#145214", "#e6e64d", "#ff5555"}


def ipc(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *args], env=env, capture_output=True, text=True).stdout.strip()


def grim(env, path):
    subprocess.run(["grim", str(path)], env=env, check=True)
    return Image.open(path).convert("RGB")


def layers(env):
    out = subprocess.run(["hyprctl", "layers"], env=env, capture_output=True, text=True).stdout
    return [(int(m[1]), int(m[2]), int(m[3]), int(m[4]), m[5]) for m in
            re.finditer(r"xywh: (\d+) (\d+) (\d+) (\d+), a: [^,]+, namespace: ([^,\s]+)", out)]


def near(c, allowed, tol=3):
    """Within a few levels of an allowed colour: a faint scanline layer lies over the 3270 screen."""
    return any(all(abs(int(c[i * 2 + 1:i * 2 + 3], 16) - int(a[i * 2 + 1:i * 2 + 3], 16)) <= tol for i in range(3)) for a in allowed)


def outside(found, allowed):
    return sorted(c for c in found if not near(c, allowed))


def colours(im, floor=60):
    """Colours that hold at least `floor` pixels (the pointer and glyph edges are a few pixels each)."""
    px = im.get_flattened_data() if hasattr(im, "get_flattened_data") else im.getdata()
    return {"#%02x%02x%02x" % c for c, n in Counter(px).items() if n >= floor}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--shots", default="")
    a = ap.parse_args()
    out = Path(a.shots) if a.shots else ROOT / ".work/textmode"
    out.mkdir(parents=True, exist_ok=True)
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    with session("VGA BLUE") as env:
        ls = layers(env)
        bar = [l for l in ls if l[4] == "dock" and l[1] == 0]
        key = [l for l in ls if l[4] == "dock" and l[1] > 600]
        check(bool(bar) and bar[0][3] % 16 == 0 and bar[0][2] == 1280, f"DOS menu bar is one full-width row of 16 px cells {bar}")
        check(bool(key) and key[0][3] == 16 and key[0][1] + key[0][3] == 720, f"DOS key bar is the last row {key}")
        ipc(env, "run", "ui:launcher")
        time.sleep(2)
        im = grim(env, out / "dos-launcher.png")
        extra = colours(im) - VGA
        check(not extra and len(colours(im)) <= 16, f"DOS launcher uses only VGA colours ({sorted(colours(im))}, extra {sorted(extra)})")
        check("#aa0000" in colours(im, 30), "the hotkey letters are red")
        ipc(env, "run", "ui:launcher")

    with session("MAINFRAME GREEN") as env:
        ls = layers(env)
        bar = [l for l in ls if l[4] == "dock"]
        check(bool(bar) and bar[0][3] == 36 and bar[0][1] == 720 - 36, f"3270 bar is two rows (PF row and OIA) at the bottom {bar}")
        im0 = grim(env, out / "ibm-rest.png")
        check(not outside(colours(im0), GREENS), f"3270 screen uses only its green set ({outside(colours(im0), GREENS)})")
        ipc(env, "run", "ui:launcher")
        time.sleep(2)
        before = grim(env, out / "ibm-launcher.png")
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "250", "3"], env=env, capture_output=True)       # wtype loses the first key of a call
        time.sleep(1.5)
        after = grim(env, out / "ibm-launcher-3.png")
        box = (330, 200, 950, 480)          # the numbered list: a digit must not filter it
        same = list(before.crop(box).get_flattened_data() if hasattr(before, "get_flattened_data") else before.crop(box).getdata()) == \
               list(after.crop(box).get_flattened_data() if hasattr(after, "get_flattened_data") else after.crop(box).getdata())
        lit = sum(1 for c in (before.crop(box).get_flattened_data() if hasattr(before, "get_flattened_data") else before.crop(box).getdata()) if abs(c[0] - 0x33) < 4 and c[1] > 0xfa and abs(c[2] - 0x33) < 4)
        check(lit > 1500, f"the numbered launcher is on screen ({lit} bright cells of ink)")
        check(same, "typing a digit leaves the numbered list as it was")
        check(not outside(colours(before), GREENS), f"3270 launcher uses only its green set ({outside(colours(before), GREENS)})")
        ipc(env, "run", "ui:launcher")
        ipc(env, "run", "ui:control")
        time.sleep(2)
        names = [l[4] for l in layers(env)]
        check("revish-sidebar" in names, f"the dot-leader CONTROL form opens {names}")
        form = grim(env, out / "ibm-control.png")
        check(not outside(colours(form), GREENS), f"3270 CONTROL uses only its green set ({outside(colours(form), GREENS)})")

    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
