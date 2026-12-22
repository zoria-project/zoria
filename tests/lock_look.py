#!/usr/bin/env python3
"""What GHOST's lock screen shows (components/GhostScan.qml) on a 1920 x 1080 screen, in a private session: your picture
and name in the frame, the head of points without a picture, letters drawn at their own size. No PAM, no hyprlock (see
tests/lock_session.py). The pictures: tests/out/lock-look-*.png.

    python3 tests/lock_look.py [face|head]
"""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageStat

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / "tests/out"
SHOTS.mkdir(exist_ok=True)
FRAME = (700, 220, 1220, 710)                                       # inside the corner marks
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def torn(im):
    """The share of 3 x 3 blocks that are one colour among those with a letter in them: near 1 for letters drawn small and enlarged."""
    im = im.convert("L")
    best = 0
    for dx in range(3):
        for dy in range(3):
            flat = inked = 0
            for x in range(dx, im.width - 3, 3):
                for y in range(dy, im.height - 3, 3):
                    v = [im.getpixel((x + i, y + j)) for i in range(3) for j in range(3)]
                    if max(v) > 60:
                        inked += 1
                        flat += max(v) - min(v) < 6
            best = max(best, flat / max(1, inked))
    return best


def case(name):
    if sys.argv[1:] and name not in sys.argv[1:]:
        return
    with tempfile.TemporaryDirectory(prefix="zoria-llook-") as work:
        env_extra = {**fixed_apps(work), "TZ": "UTC", "ZORIA_TEST_LOCK_PASSWORD": "test-lock-pass"}
        extra = {"config.lockScan": True, "config.crtEffects": False, "config.avatar": str(Path(work) / "none.png")}
        if name == "face":
            face = Path(work) / "face.png"
            subprocess.run(["magick", "-size", "512x512", "gradient:#606468-#30343a", "-fill", "#4a5a70", "-draw", "ellipse 256,480 190,170 0,360",
                            "-fill", "#c8a890", "-draw", "ellipse 256,230 95,125 0,360", "-fill", "#2a2422", "-draw", "ellipse 256,130 110,70 0,360",
                            "-draw", "circle 220,225 230,225", "-draw", "circle 292,225 302,225", "-blur", "0x3", str(face)], check=True)
            extra["config.avatar"] = str(face)
            (Path(work) / "stub-bin/getent").write_text("#!/bin/sh\necho 're-v:x:1:1:Ada Lantern:/:/bin/sh'\n")
        with session("GHOST", extra=extra, env_extra=env_extra) as env:
            out = json.loads(subprocess.run(["wlr-randr", "--json"], env=env, capture_output=True, text=True).stdout)[0]["name"]
            subprocess.run(["wlr-randr", "--output", out, "--custom-mode", "1920x1080"], env=env, check=True)
            subprocess.run(["wtype", "-k", "Escape"], env=env, timeout=10)      # the session has no keyboard before its first key
            time.sleep(2)
            subprocess.run(["sh", str(ROOT / "scripts/labwc-lock.sh")], env=env, capture_output=True, timeout=30)
            time.sleep(1.5)
            for tag, keys in (("", None), ("-typing", ["wtype", "wrong"]), ("-fail", ["wtype", "-k", "Return"])):
                if keys:
                    subprocess.run(keys, env=env, check=True, timeout=10)
                    time.sleep(0.4 if tag == "-typing" else 0.72)
                subprocess.run(["grim", str(SHOTS / f"lock-look-{name}{tag}.png")], env=env, check=True)
            time.sleep(1.5)
            subprocess.run(["wtype", "test-lock-pass"], env=env, check=True, timeout=10)
            subprocess.run(["wtype", "-k", "Return"], env=env, check=True, timeout=10)
            log = "".join(p.read_text(errors="replace") for p in Path(env["ZORIA_WORK"]).glob("qs*.log"))
        bad = [x for x in log.splitlines() if ("GhostScan" in x or "LockScreen" in x or "portrait-scan" in x) and ("WARN" in x or "ERROR" in x)]
        check(not bad, f"{name}: nothing in the log about it" + ("" if not bad else ": " + bad[0]))
        im = Image.open(SHOTS / f"lock-look-{name}.png").convert("RGB")
        check(im.size == (1920, 1080), f"{name}: the screen is 1920 x 1080 {im.size}")
        share = torn(im.crop((120, 300, 640, 500)))
        check(share < 0.25, f"{name}: the letters are drawn at their own size ({share:.2f} of their blocks are flat)")
        lit = sum(im.convert("L").crop(FRAME).histogram()[41:]) / ((FRAME[2] - FRAME[0]) * (FRAME[3] - FRAME[1]))
        check(lit > 0.3 if name == "face" else 0.005 < lit < 0.1, f"{name}: {'the picture fills the frame' if name == 'face' else 'only points are in the frame'} ({lit:.3f})")


for n in ("face", "head"):
    case(n)
print("lock look: all good" if not fails else f"lock look: {len(fails)} failed")
sys.exit(1 if fails else 0)
