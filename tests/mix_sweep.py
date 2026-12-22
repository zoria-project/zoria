#!/usr/bin/env python3
"""Mix and match outside the presets (ROADMAP 81), in one private labwc session; nothing reaches your desktop.

    python3 tests/mix_sweep.py [BAR ...]        the bar styles to walk (default: all six)

Every bar style with every surface style, at the top and at the bottom; the dock, launcher and control styles turn with
them so that each meets each bar. For every mix: the settings are set as Settings would, the shell's log is read for
script errors, and three pictures are taken: the desktop, the launcher open, CONTROL open. Per bar style a contact sheet
goes to tests/out/mix/sheet-BAR.png, and what the log said to tests/out/mix/errors.json. The looking is for eyes.
"""
import json
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

OUT = ROOT / "tests/out/mix"
BARS = ["hud", "taskbar", "plasma", "frontpanel", "deskpanel", "workbench"]
SURFACES = ["hud", "glass", "flat", "bevel", "slab"]
DOCKS = ["floating", "shelf", "taskstrip", "nextstep", "none"]
LAUNCHERS = ["palette", "menu", "grid", "two-pane", "columns", "looking-glass", "descent", "deck"]
CONTROLS = ["hud", "compact", "classic", "dashboard", "cards", "looking-glass"]
BAD = re.compile(r"ReferenceError|TypeError|is not a type|Unable to assign|is not defined|Cannot read property|Binding loop|Cannot assign")


def main():
    from PIL import Image, ImageDraw
    bars = [b for b in sys.argv[1:] if b in BARS] or BARS
    OUT.mkdir(parents=True, exist_ok=True)
    errors = json.loads((OUT / "errors.json").read_text()) if (OUT / "errors.json").exists() else {}
    with session("STANDARD") as env:
        log = Path(env["ZORIA_WORK"]) / "qs2.log"

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def shot():
            p = OUT / "now.png"
            subprocess.run(["grim", str(p)], env=env, check=True)
            return Image.open(p).convert("RGB").resize((426, 240), Image.LANCZOS)

        time.sleep(5)
        for app in ("one", "two"):
            subprocess.Popen(["foot", "-T", app], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(2)
        seen = len(log.read_text(errors="replace"))
        for bi, bar in enumerate(BARS):
            if bar not in bars:
                continue
            rows = []
            n = 0
            for si, surface in enumerate(SURFACES):
                for pi, position in enumerate(("top", "bottom")):
                    dock = DOCKS[(bi + si + pi * 2) % len(DOCKS)]
                    launcher = LAUNCHERS[(bi * 3 + n) % len(LAUNCHERS)]
                    control = CONTROLS[(bi * 2 + n) % len(CONTROLS)]
                    n += 1
                    name = f"{bar} / {surface} / {position} / dock {dock} / launcher {launcher} / control {control}"
                    for key, value in (("barStyle", bar), ("surfaceStyle", surface), ("barPosition", position), ("desktopLayout", "panel+dock"),
                                       ("dockStyle", dock), ("launcherStyle", launcher), ("controlStyle", control)):
                        ipc("action", "setting", "config." + key, value)
                    time.sleep(2.2)
                    ipc("overlays", "close")
                    time.sleep(0.6)
                    desk = shot()
                    ipc("action", "run", "ui:launcher")
                    time.sleep(1.6)
                    up = json.loads(ipc("overlays", "state") or "{}")
                    if not up.get("launcher"):                 # once more: a file saved by someone reloads this shell too
                        time.sleep(2.0)
                        ipc("action", "run", "ui:launcher")
                        time.sleep(1.6)
                        up = json.loads(ipc("overlays", "state") or "{}")
                    open_launcher = shot()
                    ipc("overlays", "close")
                    time.sleep(0.6)
                    ipc("action", "run", "ui:control")
                    time.sleep(1.6)
                    up2 = json.loads(ipc("overlays", "state") or "{}")
                    if not up2.get("control"):
                        time.sleep(2.0)
                        ipc("action", "run", "ui:control")
                        time.sleep(1.6)
                        up2 = json.loads(ipc("overlays", "state") or "{}")
                    open_control = shot()
                    ipc("overlays", "close")
                    time.sleep(0.4)
                    said = []
                    if not up.get("launcher"):
                        said.append("the launcher did not open")
                    if not up2.get("control"):
                        said.append("CONTROL did not open")
                    text = log.read_text(errors="replace")
                    fresh = [re.sub(r"\x1b\[[0-9;]*m", "", l)[-260:] for l in text[seen:].splitlines() if BAD.search(l)]
                    seen = len(text)
                    alive = ipc("bar", "current") is not None and subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "bar", "current"], env=env, capture_output=True).returncode == 0
                    if fresh or not alive or said:
                        errors[name] = (["the shell does not answer"] if not alive else []) + said + sorted(set(fresh))
                    print(("ok    " if not fresh and alive and not said else "FAIL  ") + name + (f"  ({'; '.join(said + [str(len(fresh)) + ' log lines'] if fresh else said)})" if fresh or said else ""), flush=True)
                    rows.append((name, [desk, open_launcher, open_control]))
            sheet = Image.new("RGB", (3 * 430 + 4, len(rows) * 262 + 4), (24, 24, 24))
            draw = ImageDraw.Draw(sheet)
            for r, (name, pics) in enumerate(rows):
                draw.text((6, r * 262 + 4), f"{r + 1}. {name}" + ("   !! log" if name in errors else ""), fill=(255, 200, 120) if name in errors else (230, 230, 230))
                for c, pic in enumerate(pics):
                    sheet.paste(pic, (4 + c * 430, r * 262 + 20))
            sheet.save(OUT / f"sheet-{bar}.png")
            (OUT / "errors.json").write_text(json.dumps(errors, indent=1, ensure_ascii=False))
    (OUT / "now.png").unlink(missing_ok=True)
    print(f"mix sweep: {len(errors)} mixes with script errors (tests/out/mix/errors.json)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
