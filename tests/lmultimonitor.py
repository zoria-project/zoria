#!/usr/bin/env python3
"""More than one screen on labwc, in a private headless session (tests/lsession.py): two outputs, the second at 1.5.

    python3 tests/lmultimonitor.py

labwc has no IPC that lists the shell's surfaces per output, so each output is photographed on its own (grim -o): the
STANDARD panel must run along the bottom of both, across the whole logical width, with the clock at its right end.
Pictures: .work/shots/labwc-output-1.png and -2.png. The Hyprland and Wayfire counterparts are tests/multimonitor.py and
tests/wmultimonitor.py.
"""
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"


def band(png, rows):
    """(mean colour, spread) of the bottom `rows` rows, and of a strip of the desktop above them."""
    from PIL import Image, ImageStat
    im = Image.open(png).convert("RGB")
    w, h = im.size
    bar = ImageStat.Stat(im.crop((0, h - rows, w, h)))
    desk = ImageStat.Stat(im.crop((0, h // 2 - 20, w, h // 2 + 20)))
    right = ImageStat.Stat(im.crop((w - 120, h - rows, w, h)))
    return im.size, [round(c) for c in bar.mean], [round(c) for c in desk.mean], sum(right.stddev) / 3


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("STANDARD", outputs=2) as env:
        time.sleep(6)
        heads = re.findall(r"^(HEADLESS-\d+)", subprocess.run(["wlr-randr"], env=env, capture_output=True, text=True).stdout, re.M)
        check(heads == ["HEADLESS-1", "HEADLESS-2"], f"two outputs ({heads})")
        seen = []
        for n, head in enumerate(heads, 1):
            out = SHOTS / f"labwc-output-{n}.png"
            subprocess.run(["grim", "-o", head, str(out)], env=env)
            size, bar, desk, clock = band(out, 30 if n == 1 else 45)
            seen.append(bar)
            check(bar != desk and abs(sum(bar) - sum(desk)) > 6, f"{head} ({size[0]}x{size[1]}): a panel along the bottom ({bar} over a desktop of {desk})")
            check(clock > 12, f"{head}: something drawn at its right end (the clock; spread {clock:.0f})")
        check(len(seen) == 2 and max(abs(a - b) for a, b in zip(*seen)) < 25, f"the same panel on both ({seen})")
    log = re.sub(r"\x1b\[[0-9;]*m", "", (ROOT / ".work/shots/lsession.log").read_text(errors="replace")) if (ROOT / ".work/shots/lsession.log").exists() else ""
    bad = [line for line in log.splitlines() if re.search(r"\bERROR\b", line) and "pipewire" not in line]   # no sound server here
    check(not bad, "no error with two outputs" + "".join("\n       " + line[:200] for line in bad[:6]))
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
