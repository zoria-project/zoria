#!/usr/bin/env python3
"""Settings → Terminal apps in a private Wayfire, with programs and folders of the test's own: a click on the switch, the
program opened from the shell as a window by its own name, and the preset's colours in it, also when they change.

    python3 tests/terminal_apps.py
"""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from PIL import Image  # noqa: E402
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import session  # noqa: E402

HELPER = str(ROOT / "bin/zoria-helper")


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    shots = ROOT / ".work/shots"
    shots.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="tapps-") as d:
        d = Path(d)
        apps = d / "sys/applications"
        apps.mkdir(parents=True)
        (d / "mon").write_text("#!/bin/sh\nprintf '\\n  \\033[32mcpu\\033[0m  \\033[33m██████████\\033[0m░░░░░░░░  54%%\\n  \\033[32mmem\\033[0m  \\033[33m███████\\033[0m░░░░░░░░░░░  38%%\\n\\n  painter     12.4   1.8G\\n  \\033[34mmaps\\033[0m         3.1   310M\\n'\nexec sleep 100\n")
        (d / "mon").chmod(0o755)
        for ident, name, what in (("amon", "Amon", "System monitor"), ("note", "Note", "Text editor")):
            (apps / f"{ident}.desktop").write_text(f"[Desktop Entry]\nType=Application\nName={name}\nGenericName={what}\nIcon=utilities-system-monitor\nExec={d}/mon\nTerminal=true\n")
        extra = fixed_apps(d)
        extra["XDG_DATA_DIRS"] = f"{d}/sys:{extra['XDG_DATA_DIRS']}"
        with session("STANDARD", extra={"config.crtEffects": False, "config.themeToTerminal": False}, plugins_extra=("stipc",), env_extra=extra) as env:
            def wf(method, data):
                return subprocess.run([HELPER, "wf", method, json.dumps(data)], env=env, capture_output=True, text=True).stdout

            def ipc(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True).stdout

            def click(x, y):
                wf("stipc/move_cursor", {"x": x, "y": y})
                time.sleep(0.4)
                for mode in ("press", "release"):
                    wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": mode})
                    time.sleep(0.1)

            def shot(name):
                subprocess.run(["grim", str(shots / f"{name}.png")], env=env, check=True)
                return Image.open(shots / f"{name}.png").convert("RGB")

            def views():
                try:
                    return [v for v in json.loads(wf("window-rules/list-views", {})) if v.get("app-id") in ("amon", "note", "Alacritty")]
                except (ValueError, TypeError):
                    return []

            def until(what, seconds=8):
                end = time.time() + seconds
                while time.time() < end and not what():
                    time.sleep(0.2)
                return what()

            entry = Path(extra["XDG_DATA_HOME"]) / "applications/amon.desktop"
            ipc("panel", "domain", "TERMINAL APPS")
            time.sleep(6)
            shot("terminal-apps-page")
            click(*(int(v) for v in sys.argv[1:3])) if len(sys.argv) > 2 else click(1043, 183)
            check(until(entry.exists), "the switch makes it an application")
            time.sleep(1)
            shot("terminal-apps-page-on")
            ipc("panel", "close")
            subprocess.Popen(["gio", "launch", str(entry)], env=env, stdout=(d / "app.log").open("w"), stderr=subprocess.STDOUT)
            check(until(lambda: [v["app-id"] for v in views()] == ["amon"]), f"its window goes by its own name ({[v.get('app-id') for v in views()]})")
            time.sleep(2)

            if not views():
                shot("terminal-app-none")
                print((d / "app.log").read_text()[-800:], entry.read_text() if entry.exists() else "no entry", wf("window-rules/list-views", {})[:600], sep="\n")
                return 1

            def inside(img):
                g = views()[0]["geometry"]
                return img.getpixel((g["x"] + g["width"] - 30, g["y"] + g["height"] - 30))
            look = json.loads((Path(env["XDG_STATE_HOME"]) / "zoria/app-theme.json").read_text())
            rgb = lambda c: tuple(int(c[i:i + 2], 16) for i in (1, 3, 5))
            near = lambda a, b: max(abs(x - y) for x, y in zip(a, b)) <= 6
            dark = shot("terminal-app-dark")
            print("inside", inside(dark), "preset", look["bg"], flush=True)
            subprocess.run([HELPER, "tapps", "look", "#f4f1ea", "#2b2a27", "#a85408", "#b3261e", "#8a5a00", "Iosevka Nerd Font Mono"], env=env, check=True)
            time.sleep(1.5)
            light = shot("terminal-app-light")
            check(near(inside(dark), rgb(look["bg"])) and near(inside(light), rgb("#f4f1ea")), f"in the preset's colours, and an open window follows a new look ({inside(dark)}, {inside(light)})")
    print("\n" + (f"{len(fails)} failed" if fails else "all good"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
