#!/usr/bin/env python3
"""Minimise and restore on Hyprland, in a private session.

    python3 tests/minimize.py          both config flavours: hyprland.conf (classic dispatchers) and hyprland.lua (Lua ones)

Hyprland has no minimised state: the title bar's button (and the shell) put a window on the hidden workspace
special:minimized. A task button, the dock, the window list and Alt+Tab all go through Windows.activate, which must bring
such a window back to the workspace in front, focused, instead of opening the special workspace over the desktop.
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
    return subprocess.run(["hyprctl", *args], env=env, capture_output=True, text=True).stdout.strip()


def clients(env):
    return {c["title"]: c["workspace"]["name"] for c in json.loads(hypr(env, "clients", "-j"))}


def shell(env):
    return {w["title"]: w for w in json.loads(call(env, "windowList") or "[]")}


def dispatch(env, lua, classic, expr):
    return hypr(env, "dispatch", expr) if lua else hypr(env, "dispatch", *classic)


def run(lua, fails):
    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + ("lua:  " if lua else "conf: ") + what)
        if not ok:
            fails.append(what)

    with session("STANDARD", {"config.presetName": "STANDARD"}, lua=lua) as env:
        for title in ("one", "two"):
            subprocess.Popen(["alacritty", "--title", title], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(1.5)
        time.sleep(1.5)
        check(set(shell(env)) == {"one", "two"} and not any(w["minimized"] for w in shell(env).values()), f"two windows, none minimised {shell(env)}")
        # 1. the shell minimises (a click on the focused window's task button)
        check(call(env, "minimizeTitle", "two") == "true", "the shell is asked to minimise a window")
        time.sleep(0.8)
        check(clients(env).get("two") == "special:minimized", f"it goes to the hidden workspace {clients(env)}")
        check(shell(env)["two"]["minimized"] and not shell(env)["one"]["minimized"], "the shell shows it as minimised")
        check(json.loads(hypr(env, "activeworkspace", "-j")).get("name") == "1" and not json.loads(hypr(env, "monitors", "-j"))[0]["specialWorkspace"]["name"],
              "the special workspace is not opened over the desktop")
        # 2. a task button brings it back
        check(call(env, "focusTitle", "two") == "true", "its task button is clicked")
        time.sleep(0.8)
        check(clients(env).get("two") == "1", f"it is back on the workspace in front {clients(env)}")
        check(json.loads(hypr(env, "activewindow", "-j")).get("title") == "two", "and has the focus")
        check(not shell(env)["two"]["minimized"], "the shell shows it as open again")
        check(not json.loads(hypr(env, "monitors", "-j"))[0]["specialWorkspace"]["name"], "no special workspace is left open")
        # 3. the title bar's own button (what hyprbars runs) and then the task button
        addr = next(c["address"] for c in json.loads(hypr(env, "clients", "-j")) if c["title"] == "one")
        dispatch(env, lua, ["movetoworkspacesilent", f"special:minimized,address:{addr}"],
                 'hl.dsp.window.move({ workspace = "special:minimized", follow = false, window = "address:%s" })' % addr)
        time.sleep(0.8)
        check(shell(env)["one"]["minimized"], "a window minimised by its title bar button is seen as minimised")
        # from another workspace: it comes to where you are
        dispatch(env, lua, ["workspace", "2"], "hl.dsp.focus({ workspace = 2 })")
        time.sleep(0.5)
        call(env, "focusTitle", "one")
        time.sleep(0.8)
        check(clients(env).get("one") == "2", f"restored from workspace 2, it comes to workspace 2 {clients(env)}")



def main():
    fails = []
    if not wl.LUA:                                       # 0.57 reads no hyprland.conf: Lua only
        run(False, fails)
    run(True, fails)
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
