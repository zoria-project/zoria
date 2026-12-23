#!/usr/bin/env python3
"""Every preset, every surface, one private session each: collect what the shell logs as a warning or an error.

    python3 tests/runtime_warnings.py [PRESET ...]

Opens the launcher, the control panel, the admin panel, every floating panel, the key sheet, the task list, the Alt+Tab
list, the desktop menu and a notification, then prints the distinct WARN / ERROR lines per preset. A clean shell prints
none besides the known harmless ones (missing icons in the test environment, no portal on the private bus).
"""
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from hsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

PRESETS = ["STANDARD", "PORCELAIN", "CIRRUS", "GHOST", "SLAB WORKSPACE"]   # the families of PRESETS D33 that are left
TOGGLES = ["ui:launcher", "ui:control", "ui:admin", "ui:help", "ui:session", "ui:menu", "ui:scanner", "ui:winmenu", "ui:tasklist", "ui:workspaces", "ui:clipboard", "ui:media",
           "popup-audio", "popup-calendar", "popup-net"]
PANELS = ["windows", "media", "timer", "notes", "net", "sched", "commands", "cfg"]
KNOWN = re.compile(r"Could not load icon|variable-width|qt\.qpa\.services|Failed to register with host portal|background effect"
                   r"|qt\.svg\.draw: The requested buffer size is too big"
                   # a test session has no sound server of its own (its private runtime directory: tests/privatewl.py), so no PipeWire or PulseAudio
                   r"|pipewire|PulseAudio"
                   # Quickshell 0.3: a file asked for again while it was being read; the first reading is let go, the second one counts
                   r"|got operation finished from dropped operation"
                   # bar popups opened over IPC: the bar never received an input event to hang a grabbing popup on
                   r"|Failed to create grabbing popup|Cannot attach popup"
                   # Qt 6.12: a text field going away in a headless session where no surface holds keyboard focus
                   r"|qt\.qpa\.wayland\.textinput.*Trying to disable"
                   # the installed Quickshell was built for an older Qt minor release: the distribution's to rebuild, not this shell's
                   r"|Quickshell was built against Qt")


def call(env, target, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", target, *args], env=env, capture_output=True, text=True).stdout.strip()


def exercise(env):
    for t in TOGGLES:
        action = t if ":" in t else "ui:" + t
        call(env, "action", "run", action)
        time.sleep(0.5)
        call(env, "action", "run", action)
        time.sleep(0.15)
    for p in PANELS:
        call(env, "panel", "open", p)
        time.sleep(0.5)
        call(env, "panel", "close", p)
    subprocess.run(["notify-send", "-a", "test", "A notice", "with a body"], env=env, capture_output=True)
    time.sleep(1.0)
    call(env, "action", "run", "switch:next")
    time.sleep(0.3)
    call(env, "action", "menu", "right", "300", "300")
    time.sleep(0.3)
    call(env, "action", "menu", "left", "0", "0")
    time.sleep(1.2)


def main():
    presets = [a.upper().replace("_", " ") for a in sys.argv[1:]] or PRESETS
    total = 0
    for name in presets:
        with session(name, {"config.presetName": name}, env_extra={"ZORIA_ADMIN_PANEL": "1"}) as env:
            exercise(env)
        log = re.sub(r"\x1b\[[0-9;]*m", "", (ROOT / ".work/shots/session.log").read_text(errors="replace"))
        seen = {}
        for line in log.splitlines():
            if not re.search(r"\b(WARN|ERROR)\b", line) or KNOWN.search(line):
                continue
            key = re.sub(r"0x[0-9a-f]+|\(\d+(, \d+)*\)", "", line.strip())
            seen[key] = seen.get(key, 0) + 1
        print(f"### {name}: {len(seen)} distinct")
        for key, n in sorted(seen.items(), key=lambda kv: -kv[1]):
            print(f"  {n:4d}  {key[:230]}")
        total += len(seen)
        sys.stdout.flush()
    print("CLEAN" if total == 0 else f"TOTAL {total}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
