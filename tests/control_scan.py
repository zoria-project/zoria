#!/usr/bin/env python3
"""Your identity scan under CONTROL's title (modules/sidebar/IdentStrip.qml, Config.controlScan), in private Wayfire
sessions in GHOST: off unless asked for, your picture in grey with faint scan lines, never as a negative on a light ground, the initial without one, the beam passes once and stops.
The pictures: tests/out/control-scan-*.png.

    python3 tests/control_scan.py [off|face|pale|light|initial]
"""
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageChops, ImageStat

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / "tests/out"
SHOTS.mkdir(exist_ok=True)
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def case(name, extra, preset="GHOST"):
    if sys.argv[1:] and name not in sys.argv[1:]:
        return None
    with tempfile.TemporaryDirectory(prefix="zoria-cscan-") as work:
        face = Path(work) / "face.png"
        subprocess.run(["rsvg-convert", "-w", "512", "-h", "512", str(ROOT / "assets/app-icons/zoria-strata.svg"), "-o", str(face)], check=True)
        if name in ("pale", "light"):                              # a dark figure before a pale wall, as many photographs are
            subprocess.run(["magick", "-size", "512x512", "gradient:#f4f4f4-#c8c8c8", "-fill", "#6a6a6a", "-draw", "ellipse 256,430 190,170 0,360",
                            "-fill", "#a89888", "-draw", "ellipse 256,210 95,125 0,360", "-fill", "#2a2422", "-draw", "ellipse 256,120 110,70 0,360",
                            "-draw", "circle 220,205 230,205", "-draw", "circle 292,205 302,205", "-blur", "0x4", str(face)], check=True)
        if name in ("face", "pale", "light"):
            extra = {**extra, "config.avatar": str(face)}
        with session(preset, extra={"config.crtEffects": False, **extra}, env_extra=fixed_apps(work)) as env:
            time.sleep(4)
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "control", "toggle"], env=env, capture_output=True, text=True, timeout=30)
            ims = []
            for tag, wait in (("", 2.5), ("-still", 0.7)):
                time.sleep(wait)
                p = SHOTS / f"control-scan-{name}{tag}.png"
                subprocess.run(["grim", str(p)], env=env, check=True)
                im = Image.open(p).convert("RGB")
                x, y = (400, 100) if preset == "GHOST" else (485, 120)      # the picture's place under the title
                ims.append(im.crop((im.width - x, y, im.width - x + 110, y + 110)))
            log = (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
            bad = [x for x in log.splitlines() if any(n in x for n in ("IdentS", "Sidebar.qml", "portrait-scan")) and ("WARN" in x or "ERROR" in x)]
            check(not bad, f"{name}: nothing in the log about it" + ("" if not bad else ": " + bad[0]))
            check(sum(ImageStat.Stat(ImageChops.difference(*ims)).mean) / 3 < 0.05, f"{name}: the beam has passed and nothing moves")
            if name == "light":
                wall, hair = (ImageStat.Stat(ims[0].convert("L").crop(b)).mean[0] for b in ((12, 20, 22, 30), (44, 29, 52, 37)))
                check(wall > hair + 60, f"light: a pale wall is pale and dark hair is dark, not a negative ({wall:.0f}, {hair:.0f})")
            if name in ("face", "pale"):                # the middle of it, inside the corner marks
                grey = ims[0].convert("L").crop((30, 30, 80, 80))
                low, high = grey.getextrema()
                between = sum(low + 25 < g < high - 25 for g in grey.tobytes()) / 2500
                check(high - low > 100 and between > 0.1, f"{name}: a photograph with its shades, not points ({between:.0%} between)")
                rows = [sum(grey.crop((0, y, 50, y + 1)).tobytes()) for y in range(48)]
                thirds = sorted(sum(rows[k::3]) for k in range(3))
                check(thirds[0] < 0.85 * thirds[1], f"{name}: every third row is fainter {thirds}")
            return ims[0]


off = case("off", {})
face = case("face", {"config.controlScan": True})
case("pale", {"config.controlScan": True})
light = case("light", {"config.controlScan": True}, "PORCELAIN")
initial = case("initial", {"config.controlScan": True})
apart = lambda a, b: sum(ImageStat.Stat(ImageChops.difference(a, b)).mean) / 3
if off and face and initial:
    check(apart(off, face) > 3, "switched on, your picture is there")
    check(apart(face, initial) > 3, "without a picture it is the initial")
print("control scan: " + ("all good" if not fails else f"{len(fails)} failed"))
sys.exit(bool(fails))
