#!/usr/bin/env python3
"""GHOST's launcher names what is selected (IdentCard.qml, PRESETS D54), in private Wayfire sessions with the fixed
applications of the screenshot tests: the card follows the arrow keys, the beam passes once and stops, the lists that need
the whole width have no card, and switching it off gives the plain list back. The pictures: tests/out/launcher-scan-*.png.

    python3 tests/launcher_scan.py [on|off|icons|long|me|portrait]
"""
import glob
import json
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
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def ident(im):
    """the card's part of the window: the right 262 px of a 680 px palette in the middle, without the prompt or the footer"""
    x = (im.width + 680) // 2 - 14
    return im.crop((x - 236, im.height // 2 - 210, x, im.height // 2 + 190))


def apart(a, b):
    return sum(ImageStat.Stat(ImageChops.difference(a, b)).mean) / 3


def apps(work, body):
    env = fixed_apps(work)
    if body.__name__ == "long":
        folder = Path(env["XDG_DATA_HOME"]) / "applications"
        folder.mkdir(parents=True, exist_ok=True)
        for i in range(4):
            (folder / f"long{i}.desktop").write_text(f"[Desktop Entry]\nType=Application\nName=Archive {i} " + "of everything kept since the beginning " * i +
                                                     "\nGenericName=" + "A cabinet with very many drawers " * (i + 1) + "\nExec=true\n")
    return env


def case(extra, body):
    if sys.argv[1:] and body.__name__ not in sys.argv[1:]:
        return
    with tempfile.TemporaryDirectory(prefix="zoria-scan-") as work, \
            session("GHOST", extra={"config.crtEffects": False, **extra}, env_extra=apps(work, body)) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def key(*names):                                # a new keyboard loses its first key: a Shift goes first
            subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", *[x for n in names for x in ("-k", n, "-s", "60")]], env=env, check=True)

        def shot(tag, wait=1.0):
            time.sleep(wait)
            p = SHOTS / f"launcher-scan-{tag}.png"
            subprocess.run(["grim", str(p)], env=env, check=True)
            return Image.open(p).convert("RGB")

        def typed(text):
            subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-d", "40", text], env=env, check=True)

        time.sleep(4)
        body(env, ipc, key, shot, typed)
        log = (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
        bad = [x for x in log.splitlines() if ("IdentCard" in x or "Launcher.qml" in x or "ident-points" in x or "IdentScan" in x) and ("WARN" in x or "ERROR" in x)]
        check(not bad, "nothing in the log about the card" + ("" if not bad else ": " + bad[0]))


def on(env, ipc, key, shot, typed):
    (state,) = glob.glob(env["ZORIA_WORK"] + "/state/quickshell/by-shell/*/settings.json")
    now = time.time() * 1000
    Path(state).with_name("usage.json").write_text(json.dumps({
        "app:Files": {"n": 41, "last": now - 720000}, "app:Firefox": {"n": 30, "last": now - 90000000}, "app:Music": {"n": 9, "last": now - 3 * 86400000}}))
    ipc("action", "run", "ui:launcher")
    time.sleep(1.5)
    typed(">reload")
    time.sleep(0.5)
    key("Return")
    time.sleep(7)
    ipc("action", "run", "ui:launcher")
    first = shot("open", 2)
    still = shot("still", 0.6)
    check(apart(ident(first), ident(still)) < 0.05, "the beam has passed and nothing on the card moves")
    key("Down")
    second = shot("down")
    check(apart(ident(first), ident(second)) > 0.5, "the next row: the card says something else")
    key("Down", "Down", "Down")
    shot("down4")
    typed("fi")
    shot("fi")
    typed("zzq")
    shot("notyet")
    key(*["BackSpace"] * 5)
    typed("2+2")
    shot("calc")
    key(*["BackSpace"] * 3)
    typed(">")
    shot("commands")
    key("BackSpace")
    typed("scribe")
    shot("panel")                                       # 110 = MIASMA


def off(env, ipc, key, shot, typed):
    ipc("action", "run", "ui:launcher")
    a = shot("off", 2)
    key("Down")
    b = shot("off-down")
    check(apart(ident(a).crop((60, 100, 262, 320)), ident(b).crop((60, 100, 262, 320))) < 0.05, "switched off: no card beside the list")


SHOTS.mkdir(parents=True, exist_ok=True)
case({}, on)
case({"config.launcherScan": False}, off)


def icons(env, ipc, key, shot, typed):
    """the list follows the icon style (letters are GHOST's own, for its mono style): colour in the icons' column"""
    ipc("action", "run", "ui:launcher")
    im = shot("icons", 2)
    left = (im.width - 680) // 2 + 20
    column = im.crop((left, im.height // 2 - 130, left + 26, im.height // 2 + 170)).convert("HSV").split()[1]
    check(ImageStat.Stat(column).mean[0] > 40, "the theme's icons show in the list when Settings asks for them")


case({"config.iconStyle": "theme"}, icons)


def long(env, ipc, key, shot, typed):
    """names and descriptions wider than the list are cut short (that no width loops: test_launcher_row.py)"""
    ipc("action", "run", "ui:launcher")
    time.sleep(1.5)
    typed("archive")
    shot("long", 1.5)
    key("Down", "Down", "Down")
    shot("long-last")
    for words in ("fi", "archive", "e"):                # shown again with other rows
        ipc("action", "run", "ui:launcher")
        time.sleep(0.6)
        ipc("action", "run", "ui:launcher")
        time.sleep(0.8)
        typed(words)
        time.sleep(0.4)
    key(*["BackSpace"] * 1)
    time.sleep(0.5)


case({}, long)
case({"config.launcherScan": False}, long)


def me(env, ipc, key, shot, typed):
    """opened with you on the scanner; a row picked or a word typed puts the result there, and opened again it is you"""
    ipc("action", "run", "ui:launcher")
    first = shot("me", 2.5)
    check(apart(ident(first), ident(shot("me-still", 0.6))) < 0.05, "you: the beam has passed and nothing moves")
    key("Down")
    check(apart(ident(first), ident(shot("me-down"))) > 0.5, "the next row picked: it is on the scanner")
    typed("fi")
    check(apart(ident(first), ident(shot("me-typed"))) > 0.5, "typed: the result is on the scanner")
    ipc("action", "run", "ui:launcher")
    time.sleep(1)
    ipc("action", "run", "ui:launcher")
    check(apart(ident(first), ident(shot("me-again", 2.5))) < 0.5, "opened again: you")


FACE = Path(tempfile.gettempdir()) / f"zoria-scan-face-{__import__('os').getpid()}.png"
subprocess.run(["rsvg-convert", "-w", "512", "-h", "512", str(ROOT / "assets/app-icons/zoria-strata.svg"), "-o", str(FACE)], check=True)
case({"config.launcherScanShows": "portrait-first", "config.avatar": str(FACE)}, me)


def portrait(env, ipc, key, shot, typed):
    """the portrait stays whatever is picked; what is said under it follows the list"""
    ipc("action", "run", "ui:launcher")
    parts = [ident(shot("portrait", 2.5)), None]
    key("Down")
    parts[1] = ident(shot("portrait-down", 1.6))
    pictures, words = [[p.crop(box) for p in parts] for box in ((0, 0, 236, 180), (0, 180, 236, 400))]
    check(apart(*pictures) < 0.05, "another row picked: the portrait stays")
    check(apart(*words) > 0.5, "and what is said is the result's")


case({"config.launcherScanShows": "portrait", "config.avatar": str(FACE)}, portrait)
FACE.unlink()
print("launcher scan: all good" if not fails else f"launcher scan: {len(fails)} failed")
sys.exit(1 if fails else 0)
