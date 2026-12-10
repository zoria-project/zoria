#!/usr/bin/env python3
"""A one-colour preset's icons need not be forced (the user, 2026-12-10), in a private labwc session.

    python3 tests/preset_icons.py

GHOST and its variants draw every icon in their ink (`config.iconStyle` "mono"). `config.presetIcons` decides:
"preset" keeps that, "icons" keeps the colour icons, "system" also follows the desktop's icon theme. Checked: a switch
to GHOST with "icons" lands on colour icons; changing it back to "preset" there recolours them at once; a switch to a
GHOST variant then gives mono again; "icons" chosen there gives colour icons without a switch.
Pictures: .work/shots/preset-icons-*.png.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("STANDARD", {"config.presetIcons": "icons"}) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def get(key):
            for _ in range(20):                      # a preset switch reloads the shell: wait until it answers again
                try:
                    return json.loads(ipc("get", key))
                except ValueError:
                    time.sleep(0.5)
            return None

        def switch(name):
            ipc("preset", name)
            for _ in range(30):
                time.sleep(0.5)
                if get("config.presetName") == name:
                    break
            time.sleep(2)

        time.sleep(5)
        switch("GHOST")
        check(get("config.presetName") == "GHOST", "GHOST applied")
        check(get("config.iconStyle") == "theme", f"with colour icons chosen, GHOST keeps them ({get('config.iconStyle')})")
        subprocess.run(["grim", str(SHOTS / "preset-icons-colour.png")], env=env)
        ipc("setting", "config.presetIcons", '"preset"')
        time.sleep(1)
        check(get("config.iconStyle") == "mono", f"'as the preset says' recolours them at once ({get('config.iconStyle')})")
        subprocess.run(["grim", str(SHOTS / "preset-icons-mono.png")], env=env)
        switch("TUNGSTEN")
        check(get("config.iconStyle") == "mono", f"a GHOST variant is mono again ({get('config.iconStyle')})")
        ipc("setting", "config.presetIcons", '"icons"')
        time.sleep(1)
        check(get("config.iconStyle") == "theme", f"colour icons chosen there, no switch needed ({get('config.iconStyle')})")
        check(get("config.presetIcons") == "icons", "the choice is kept")
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
