#!/usr/bin/env python3
"""KDE's applications follow the preset while they run (the user, 2026-12-09: "force theming of Gwenview and KDE's
applications"). A private labwc session under KDE's own platform theme (scripts/qt-theme.sh picks it when it is
installed): Gwenview is started once, the preset changes under it twice, and each time its window is the new preset's
colours without a restart. Its data folder is the test's own, so nothing of the user's recent files is read or shown.

    python3 tests/kde_apps.py
"""
import json
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"


def main():
    from PIL import Image
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    theme = subprocess.run(["sh", str(ROOT / "scripts/qt-theme.sh")], capture_output=True, text=True, env={"PATH": "/usr/bin:/bin"}).stdout.strip()
    if theme != "kde":
        print("SKIP  KDE's platform theme is not installed: its applications are right when they start, not while they run")
        return 0
    SHOTS.mkdir(parents=True, exist_ok=True)
    data = tempfile.mkdtemp(prefix="revish-kde-data-")
    with session("PORCELAIN", env_extra={"XDG_DATA_HOME": data, "QT_QPA_PLATFORMTHEME": "kde", "REVISH_KDE_SIGNAL": "1"}) as env:
        work = Path(env["REVISH_WORK"])
        pics = work / "pics"
        pics.mkdir()
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "color=c=gray:s=64x64", "-frames:v", "1", "-y", str(pics / "card.png")])

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def desktop(key):
            return json.loads(ipc("action", "get", key) or '""').lower()

        def window(name):
            p = SHOTS / f"kde-{name}.png"
            subprocess.run(["grim", str(p)], env=env, check=True)
            return "#%02x%02x%02x" % Image.open(p).convert("RGB").getpixel((700, 470))      # the middle of Gwenview's file view

        def lum(c):
            return 0.299 * int(c[1:3], 16) + 0.587 * int(c[3:5], 16) + 0.114 * int(c[5:7], 16)

        def settled(name, dark):
            end = time.time() + 25
            c = window(name)
            while time.time() < end and (lum(c) < 110) != dark:
                time.sleep(1)
                c = window(name)
            return c

        time.sleep(4)
        prof = subprocess.run([str(ROOT / "bin/revish-helper"), "profile", "path"], env=env, capture_output=True, text=True).stdout.strip()
        app = subprocess.Popen(["sh", str(ROOT / "scripts/with-profile.sh"), "gwenview", str(pics)], env=env,
                               stdout=open(work / "gwenview.log", "w"), stderr=subprocess.STDOUT)
        time.sleep(8)
        first = settled("porcelain", False)
        check(lum(first) > 180, f"started under PORCELAIN, Gwenview is light ({first}; the desktop's background is {desktop('theme.bg')})")
        kg = (Path(prof) / "kdeglobals").read_text()
        check("[UiSettings]" not in kg and "[Colors:View]" in kg, "the profile's kdeglobals holds the colours and names no scheme of an application's own")
        # KDE reads "key = value" as well as "key=value"; the helper's writer puts spaces round "=" (common.cpp writeIni)
        style_ok = re.search(r"(?m)^font\s*=", kg) and re.search(r"(?m)^widgetStyle\s*=\s*Fusion", kg)
        check(bool(style_ok), "and the preset's font and a plain widget style")

        ipc("action", "preset", "GHOST")
        second = settled("ghost", True)
        check(lum(second) < 60 and app.poll() is None, f"GHOST: the same window turned dark without a restart ({second})")
        ipc("action", "preset", "PORCELAIN")
        third = settled("porcelain-again", False)
        check(lum(third) > 180 and app.poll() is None, f"and light again with PORCELAIN ({third})")
        log = subprocess.run(["qs", "-p", str(ROOT), "log"], env=env, capture_output=True, text=True).stdout
        bad = [l for l in log.splitlines() if "ERROR" in l and "pipewire" not in l and "notification" not in l]
        check(not bad, "the shell itself runs clean under KDE's platform theme" + (": " + bad[0][-140:] if bad else ""))
        subprocess.run(["grim", str(SHOTS / "kde-shell.png")], env=env)
        app.terminate()
    print("kde applications: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
