#!/usr/bin/env python3
"""KDE's applications follow the preset (the user, 2026-12-09: "force theming" of Gwenview and the KDE applications), in
a private labwc session with a data folder of its own. Outside Plasma they paint with a colour scheme picked by name
(UiSettings/ColorScheme, else light Breeze), so the shell writes its colours as one scheme file and names it in the
session's profile. Checked: the two files, their colours after a preset switch, and Gwenview itself under a dark preset
(no light toolbar or status bar left).

    python3 tests/kde_apps_theme.py
"""
import json
import shutil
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

    SHOTS.mkdir(parents=True, exist_ok=True)
    data = Path(tempfile.mkdtemp(prefix="revish-kde-data-"))
    with session("STANDARD", env_extra={"XDG_DATA_HOME": str(data)}) as env:
        work = Path(env["REVISH_WORK"])

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def rgb(hexcolour):
            h = hexcolour.lstrip("#")
            return ",".join(str(int(h[i:i + 2], 16)) for i in (0, 2, 4))

        def section(text, name):
            out, on = {}, False
            for line in text.splitlines():
                if line.startswith("["):
                    on = line.strip() == f"[{name}]"
                elif on and "=" in line:
                    k, v = line.split("=", 1)
                    out[k.strip()] = v.strip()
            return out

        time.sleep(5)
        prof = Path(subprocess.run([str(ROOT / "bin/revish-helper"), "profile", "path"], env=env, capture_output=True, text=True).stdout.strip())
        scheme = data / "color-schemes/ReviSH-Live.colors"

        def settled(want):
            end = time.time() + 20
            while time.time() < end:
                if scheme.exists() and section(scheme.read_text(), "Colors:Window").get("BackgroundNormal") == want:
                    return True
                time.sleep(0.5)
            return False

        bg = json.loads(ipc("action", "get", "theme.bg"))
        check(settled(rgb(bg)), f"the preset's colours are a scheme file KDE's applications can pick ({scheme.name}, window {rgb(bg)})")
        k = (prof / "kdeglobals").read_text()
        # under KDE's own platform theme the name stays out of UiSettings: there it would count as the application's own
        # choice and freeze its colours (tools/helper/adapters/look.cpp); the colours are read from General instead
        kde_theme = env.get("QT_QPA_PLATFORMTHEME") == "kde"
        ui_ok = ("ColorScheme" not in section(k, "UiSettings")) if kde_theme else section(k, "UiSettings").get("ColorScheme") == "ReviSH-Live"
        check(ui_ok and section(k, "General").get("ColorScheme") == "ReviSH-Live",
              f"the session's profile names that scheme ({'General only, under KDE platform theme' if kde_theme else 'UiSettings and General'})")
        check(section(scheme.read_text(), "General").get("Name") == "ReviSH-Live", "the file is called what the profile asks for")
        check(section(k, "Colors:Window").get("BackgroundNormal") == rgb(bg), "and the profile's own colours say the same")

        if shutil.which("gwenview"):
            pic = work / "dark.png"
            subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "color=c=0x202020:s=320x200", "-frames:v", "1", "-y", str(pic)], check=True)
            before = SHOTS / "kde-apps-before.png"
            subprocess.run(["grim", str(before)], env=env, check=True)
            app = subprocess.Popen(["sh", str(ROOT / "scripts/with-profile.sh"), "gwenview", str(pic)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(9)
            after = SHOTS / "kde-apps-gwenview.png"
            subprocess.run(["grim", str(after)], env=env, check=True)
            a, b = Image.open(before).convert("RGB"), Image.open(after).convert("RGB")
            w, h = a.size
            pa, pb = a.load(), b.load()
            changed = [(x, y) for y in range(0, h, 3) for x in range(0, w, 3) if pa[x, y] != pb[x, y]]
            light = [p for p in changed if min(pb[p[0], p[1]]) > 200]
            check(len(changed) > 3000, f"Gwenview opened ({len(changed)} samples of the screen changed)")
            check(len(light) < len(changed) * 0.03, f"under a dark preset no light toolbar or status bar is left ({len(light)} light of {len(changed)} samples)")
            app.terminate()
            try:
                app.wait(10)
            except subprocess.TimeoutExpired:
                app.kill()
        else:
            print("skip  Gwenview is not installed: the files alone were checked")

        ipc("action", "preset", "PORCELAIN")
        time.sleep(4)
        light_bg = json.loads(ipc("action", "get", "theme.bg"))
        check(light_bg != bg and settled(rgb(light_bg)), f"a preset switch rewrites the scheme (window {rgb(light_bg)})")
        later = (prof / "kdeglobals").read_text()
        check(section(later, "General").get("ColorScheme") == "ReviSH-Live"
              and (kde_theme or section(later, "UiSettings").get("ColorScheme") == "ReviSH-Live"), "and the profile still names it")
    print("kde apps: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
