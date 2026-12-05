#!/usr/bin/env python3
"""The shell's own Hyprland commands under both config flavours, in a private session.

    python3 tests/hyprcommands.py      hyprland.conf (classic dispatchers) and hyprland.lua (Lua ones)

A hyprland.lua session (the stock one on 0.56) refuses the classic dispatcher names, so the pager's workspace switch
(scripts/kwin.sh) and LOG OUT (services/Compositor.qml) must send the form the running Hyprland takes.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from hsession import session  # noqa: E402
from shots import ROOT  # noqa: E402


def call(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *args], env=env, capture_output=True, text=True).stdout.strip()


def hypr(env, *args):
    return subprocess.run(["hyprctl", *args], env=env, capture_output=True, text=True)


def workspace(env):
    return json.loads(hypr(env, "activeworkspace", "-j").stdout).get("id")


def run(lua, fails):
    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + ("lua:  " if lua else "conf: ") + what)
        if not ok:
            fails.append(what)

    with session("STANDARD", {"config.presetName": "STANDARD"}, lua=lua) as env:
        check(workspace(env) == 1, "the session starts on workspace 1")
        subprocess.run(["sh", str(ROOT / "scripts/kwin.sh"), "switch", "3"], env=env, capture_output=True)
        time.sleep(0.6)
        check(workspace(env) == 3, f"the pager's switch reaches workspace 3 (now {workspace(env)})")
        state = subprocess.run(["sh", str(ROOT / "scripts/kwin.sh"), "state"], env=env, capture_output=True, text=True).stdout
        check("CUR 3" in state, f"and the shell reads it back ({' '.join(state.split())})")
        check(subprocess.run(["sh", str(ROOT / "scripts/kwin.sh"), "switch", "2; exit"], env=env, capture_output=True).returncode == 1 and workspace(env) == 3,
              "a switch target that is not a number is refused")
        subprocess.run(["sh", str(ROOT / "scripts/kwin.sh"), "switch", "1"], env=env, capture_output=True)
        time.sleep(0.6)
        labels = json.loads(call(env, "menu", "session", "400", "400") or "[]")
        check("Log Out" in labels, f"the session menu offers Log Out {labels}")
        check(hypr(env, "version").returncode == 0, "Hyprland answers before the logout")
        call(env, "menuPick", "Log Out")
        gone, t0 = False, time.time()
        while time.time() - t0 < 10 and not gone:
            time.sleep(0.5)
            gone = hypr(env, "version").returncode != 0
        check(gone, "Log Out ends the Hyprland session")


def main():
    fails = []
    for lua in ((True,) if wl.LUA else (False, True)):        # 0.57 reads no hyprland.conf: Lua only
        run(lua, fails)
    print("FAILED: " + "; ".join(fails) if fails else "hyprland commands: all checks passed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
