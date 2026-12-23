#!/usr/bin/env python3
"""The cascading column with a trace (launcher style "descent", LookingGlassLauncher.qml in GHOST's dress), in a private
Wayfire session with the fixed applications of the screenshot tests: Enter goes in, a choice acts, going back returns to the
row it left, each level leaves an outline behind the column, typing searches, Escape goes back and then closes.
The pictures: tests/out/launcher-descent-*.png.

    python3 tests/launcher_descent.py
"""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / "tests/out"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def outlines(im):
    """the frames' left edges, from the outermost to the column's own (the bright one), under the field"""
    y, left, n = im.height // 2 - 40, im.width // 2 - 204, 0
    for x in range(left, left + 80):
        a, b, c = (im.getpixel((k, y))[0] for k in (x - 1, x, x + 1))
        if b > a + 20 and b > c + 20:
            n += 1
            if b > 150:
                break
    return n


SHOTS.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix="zoria-desc-") as work, \
        session("GHOST", extra={"config.crtEffects": False, "config.launcherStyle": "descent", "config.iconStyle": "theme"}, env_extra=fixed_apps(work)) as env:
    def ipc(*a):
        return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

    def key(*names):                                    # a new keyboard loses its first key: a Shift goes first
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "250", *[x for n in names for x in ("-k", n, "-s", "50")]], env=env, check=True)

    def shot(tag, wait=0.8):
        time.sleep(wait)
        p = SHOTS / f"launcher-descent-{tag}.png"
        subprocess.run(["grim", str(p)], env=env, check=True)
        return Image.open(p).convert("RGB")

    def icons():
        time.sleep(0.4)
        return ipc("action", "get", "config.iconStyle").strip('"')

    time.sleep(4)
    ipc("action", "run", "ui:launcher")
    top = shot("root", 1.6)
    key("Down", "Down", "Down", "Return")               # Style
    shot("style")
    key(*["Down"] * 5, "Return")                        # Icon Rendering
    deep = shot("icons")
    n0, n2 = outlines(top), outlines(deep)
    check(n2 == n0 + 2, f"two levels in, two more outlines ({n0} -> {n2})")
    key("Down", "Down", "Return")
    check(icons() == "native", "a choice acts (icons: native)")
    key("Left", "Return", "Return")
    check(icons() == "theme", "going back returns to the row it left, and in again")
    key("Escape", "Escape", "Return")                   # back to the top, on Style again
    check(outlines(shot("back")) == n0 + 1, "Escape goes back level by level")
    key("Escape", "Up", "Up", "Up", "Return")           # Apps
    shot("apps")
    subprocess.run(["wtype", "-k", "Shift_L", "-s", "250", "-d", "40", "night"], env=env, check=True)
    shot("search")
    # what ends the session answers to its whole name only: "sh" is in "Shut Down", "re" in "Restart Computer". Never Enter here.
    def found(words):
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "250", "-M", "ctrl", "a", "-m", "ctrl", "-d", "40", words], env=env, check=True)
        time.sleep(0.8)
        return json.loads(ipc("launcher", "acts") or "[]")
    ends = {"Shut Down", "Restart Computer", "Log Out", "Suspend"}
    got = {w: found(w) for w in ("sh", "re", "log", "power", "s")}
    check(not any(ends & set(v) for v in got.values()) and any(got.values()), f"a few letters never offer to end the session ({got})")
    got = {w: found(w) for w in ("shut down", "poweroff", "reboot", "log out", "suspend")}
    check([len(ends & set(v)) for v in got.values()] == [1] * 5, f"the whole name does ({got})")
    key("Escape", "Escape", "Escape")
    time.sleep(0.8)
    shut = shot("closed")
    check(shut.getpixel((shut.width // 2, shut.height // 2)) != deep.getpixel((shut.width // 2, shut.height // 2)) and outlines(shut) <= n0, "the last Escape closes it")
    log = (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
    bad = [x for x in log.splitlines() if ("Launcher" in x or "launcher" in x) and ("WARN" in x or "ERROR" in x)]
    check(not bad, "nothing in the log about the launcher" + ("" if not bad else ": " + bad[0]))

print("launcher descent: all good" if not fails else f"launcher descent: {len(fails)} failed")
sys.exit(1 if fails else 0)
