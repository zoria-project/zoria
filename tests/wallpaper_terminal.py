#!/usr/bin/env python3
"""Two switches that must reach what they name, in a private Hyprland session.

    python3 tests/wallpaper_terminal.py

1. "CRT scanlines + grain" off: no panel draws the effect (the settings and admin panels used to, whatever the switch said).
2. Colours taken from the wallpaper reach the terminal: alacritty's palette follows the shell's colours instead of keeping
   the palette the preset named, and "Reset preset to default" brings the preset's own colours back (applying it again keeps your changes).
"""
import json
import subprocess
import sys
import tempfile
import time
import tomllib
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageStat

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from hsession import session  # noqa: E402
from shots import ROOT  # noqa: E402


def call(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *args], env=env, capture_output=True, text=True).stdout.strip()


def grab(env, path):
    wl.move_cursor(env, 1279, 719)
    time.sleep(0.4)
    subprocess.run(["grim", str(path)], env=env, check=True)
    return Image.open(path).convert("L")


def flicker(env, work, name):
    """How much two shots taken a moment apart differ: the film grain moves twelve times a second, a still panel does not."""
    a = grab(env, work / f"{name}-a.png")
    time.sleep(0.5)
    b = grab(env, work / f"{name}-b.png")
    # inside the panel, away from the clock and the meters of the bar, and left of ADMIN's SHELL: its blinking cursor
    # (x 856) made one run in three see a "moving" panel with the grain off (2026-12-19)
    box = (340, 120, 820, 600)
    return ImageStat.Stat(ImageChops.difference(a.crop(box), b.crop(box))).mean[0]


def terminal(env):
    """alacritty's generated palette in the session's profile, or {} while it is not written."""
    path = Path(env["XDG_CONFIG_HOME"]) / "zoria/profiles/native/alacritty/zoria.toml"
    try:
        return tomllib.loads(path.read_text())["colors"]["primary"]
    except (OSError, KeyError, tomllib.TOMLDecodeError):
        return {}


def wait(what, timeout=20):
    t0 = time.time()
    while time.time() - t0 < timeout:
        if what():
            return True
        time.sleep(0.5)
    return False


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    work = Path(tempfile.mkdtemp(prefix="zoria-wt-"))
    # MAXIMALIST has the effect on; the same panel is looked at with the switch on and off.
    with session("MAXIMALIST", {"config.presetName": "MAXIMALIST", "config.visualizer": False}, env_extra={"ZORIA_ADMIN_PANEL": "1"}) as env:
        # Settings is an application of its own since ROADMAP 7.3 (a window outside the shell): the grain is the
        # shell's, so ADMIN, still a panel of the shell, is the one looked at
        for panel, action in (("admin", "ui:admin"),):
            call(env, "setting", "config.crtEffects", "true")
            call(env, "run", action)
            time.sleep(2.5)
            on = flicker(env, work, panel + "-on")
            call(env, "setting", "config.crtEffects", "false")
            time.sleep(1.0)
            off = flicker(env, work, panel + "-off")
            check(on > 0.3, f"{panel}: with the switch on the grain is drawn (two shots differ by {on:.2f})")
            check(off < 0.05, f"{panel}: with the switch off the panel is still (two shots differ by {off:.3f})")
            call(env, "run", action)
            time.sleep(1.0)

    with session("STANDARD", {"config.presetName": "STANDARD"}) as env:
        own = json.loads((ROOT / "presets/standard.json").read_text())["values"]["theme.bg"].lower()
        picture = work / "wall.png"
        img = Image.new("RGB", (640, 360), "#3b1d5e")
        ImageDraw.Draw(img).rectangle((0, 200, 640, 360), fill="#e0732a")
        img.save(picture)
        before = json.loads(call(env, "get", "theme.bg"))
        call(env, "themeFromWallpaper", str(picture))
        check(wait(lambda: json.loads(call(env, "get", "theme.bg") or '""') != before), "the shell takes its colours from the picture")
        bg, fg = (json.loads(call(env, "get", k)).lower() for k in ("theme.bg", "theme.fg"))
        ok = wait(lambda: terminal(env).get("background", "").lower() == bg)
        check(ok, f"the terminal's background is the shell's ({terminal(env).get('background')} / {bg})")
        check(terminal(env).get("foreground", "").lower() == fg, f"and its text colour too ({terminal(env).get('foreground')} / {fg})")
        check(bg != own, "which is not the preset's own ground")
        # applying STANDARD again would keep the wallpaper's colours: a preset remembers your changes to it (services/
        # PresetMemory.js). "Reset preset to default" (Settings → Changes) is what brings the preset's own back.
        subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "settings", "invoke", "resetAllOverrides", "%5B%5D"], env=env, capture_output=True, text=True)
        # STANDARD's terminal follows the desktop ("config.terminalPalette": "shell"): its ground is the preset's own
        own = json.loads((ROOT / "presets/standard.json").read_text())["values"]["theme.bg"].lower()
        ok = wait(lambda: terminal(env).get("background", "").lower() == own)
        check(ok, f"resetting the preset brings the preset's own colours back to the terminal ({terminal(env).get('background')} / {own})")

    print("FAILED: " + "; ".join(fails) if fails else "grain switch and wallpaper colours: all checks passed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
