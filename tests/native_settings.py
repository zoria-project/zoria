#!/usr/bin/env python3
"""Settings and actions that used to assume KDE, in a private Hyprland session.

    python3 tests/native_settings.py

The INPUT page writes the session's own file and the generated compositor part (never a KDE file), KDE-only knobs and
commands are not offered, and the shell loads the pages that changed without a warning.
"""
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from hsession import session  # noqa: E402
from shots import ROOT  # noqa: E402


def call(env, target, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", target, *args], env=env, capture_output=True, text=True).stdout.strip()


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    with session("BLACK/RED", {"config.presetName": "BLACK/RED"}, env_extra={"ZORIA_ADMIN_PANEL": "1"}) as env:
        cfg = Path(env["ZORIA_BASE_CONFIG_HOME"])
        time.sleep(2)
        check(call(env, "action", "get", "kde.repeatRate") == '"25"', "the INPUT page reads the session's own values")
        check(call(env, "action", "setting", "kde.repeatRate", "44") == "true", "a value is set from the settings")
        check(call(env, "action", "setting", "kde.layouts", "pl,us") == "true", "and a keyboard layout")
        # the shell runs the two settings one after the other, each re-rendering: wait for both, not just the first.
        # hypr/zoria.conf is hyprlang (0.56 and older), hypr/zoria-session.lua what a 0.57 session reads.
        conf, lua = cfg / "hypr/zoria.conf", cfg / "hypr/zoria-session.lua"

        def landed():
            text = conf.read_text() if conf.exists() else ""
            code = lua.read_text() if lua.exists() else ""
            return ("repeat_rate = 44" in text and "kb_layout = pl,us" in text
                    and "repeat_rate = 44" in code and 'kb_layout = "pl,us"' in code)
        t0 = time.time()
        while time.time() - t0 < 15 and not landed():
            time.sleep(0.5)
        check(landed(), "both reach the generated Hyprland files (hyprlang and Lua)")
        state = json.loads((cfg / "zoria/input.json").read_text()) if (cfg / "zoria/input.json").exists() else {}
        check(state == {"repeatRate": 44, "layouts": "pl,us"}, f"only what was set is remembered {state}")
        check(not any((cfg / n).exists() for n in ("kcminputrc", "kxkbrc", "kdeglobals", "kwinrc")), "no KDE file is written")
        for action in ("ui:admin", "ui:launcher", "ui:help"):
            call(env, "action", "run", action)
            time.sleep(0.8)
            call(env, "action", "run", action)
        call(env, "panel", "open", "cfg")
        for page in ("INPUT", "LOCK", "THEMES", "SHORTCUTS"):
            call(env, "panel", "domain", page)
            time.sleep(0.6)
        call(env, "panel", "close", "cfg")
        time.sleep(1)
    log = re.sub(r"\x1b\[[0-9;]*m", "", (ROOT / ".work/shots/session.log").read_text(errors="replace"))
    bad = [l for l in log.splitlines() if re.search(r"\b(WARN|ERROR)\b", l)
           and not re.search(r"Could not load icon|variable-width|qt\.qpa\.services|host portal|background effect|qt\.svg\.draw|grabbing popup|attach popup|textinput.*Trying to disable|Quickshell was built against Qt|pipewire|PulseAudio|finished from dropped operation", l)]   # no sound server in a test session; a read Quickshell let go of
    check(not bad, "the changed pages load without a warning" + ("".join("\n       " + l[:200] for l in bad[:6])))
    src = (ROOT / "services/admin/CatPower.qml").read_text() + (ROOT / "modules/launcher/Launcher.qml").read_text()
    check("org.kde.Shutdown" not in src, "no action in the admin panel or the launcher calls KDE's logout")

    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
