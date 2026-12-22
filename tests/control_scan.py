#!/usr/bin/env python3
"""Your identity scan under CONTROL's title (modules/sidebar/IdentStrip.qml, Config.controlScan), in private Wayfire
sessions in GHOST: off unless asked for, your picture as points, the initial without one, the beam passes once and stops.
The pictures: tests/out/control-scan-*.png.

    python3 tests/control_scan.py [off|face|initial]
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


def case(name, extra):
    if sys.argv[1:] and name not in sys.argv[1:]:
        return None
    with tempfile.TemporaryDirectory(prefix="zoria-cscan-") as work:
        face = Path(work) / "face.png"
        subprocess.run(["rsvg-convert", "-w", "512", "-h", "512", str(ROOT / "assets/app-icons/zoria-strata.svg"), "-o", str(face)], check=True)
        if name == "face":
            extra = {**extra, "config.avatar": str(face)}
        with session("GHOST", extra={"config.crtEffects": False, **extra}, env_extra=fixed_apps(work)) as env:
            time.sleep(4)
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "run", "ui:sidebar"], env=env, capture_output=True, text=True, timeout=30)
            ims = []
            for tag, wait in (("", 2.5), ("-still", 0.7)):
                time.sleep(wait)
                p = SHOTS / f"control-scan-{name}{tag}.png"
                subprocess.run(["grim", str(p)], env=env, check=True)
                im = Image.open(p).convert("RGB")
                ims.append(im.crop((im.width - 400, 100, im.width - 290, 210)))        # the picture's place under the title
            log = (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
            bad = [x for x in log.splitlines() if any(n in x for n in ("IdentS", "Sidebar.qml", "face-points")) and ("WARN" in x or "ERROR" in x)]
            check(not bad, f"{name}: nothing in the log about it" + ("" if not bad else ": " + bad[0]))
            check(sum(ImageStat.Stat(ImageChops.difference(*ims)).mean) / 3 < 0.05, f"{name}: the beam has passed and nothing moves")
            return ims[0]


off = case("off", {})
face = case("face", {"config.controlScan": True})
initial = case("initial", {"config.controlScan": True})
apart = lambda a, b: sum(ImageStat.Stat(ImageChops.difference(a, b)).mean) / 3
if off and face and initial:
    check(apart(off, face) > 3, "switched on, your picture is there")
    check(apart(face, initial) > 3, "without a picture it is the initial")
print("control scan: " + ("all good" if not fails else f"{len(fails)} failed"))
sys.exit(bool(fails))
