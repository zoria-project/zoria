#!/usr/bin/env python3
"""Desktop clicks, the panel's task buttons and the Alt+Tab list, in a private Wayfire session (tests/wsession.py).

    python3 tests/clicks.py

The composed RIO menu lists windows. BLACK/RED answers right with the desktop menu and middle
with the window list, and its panel lists open windows only (the dock holds the launchers). The Alt+Tab list is stepped
over IPC, the way the compositor's binding does it; a synthetic keyboard does not trigger Wayfire's bindings.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wsession import session, ipc  # noqa: E402
from shots import ROOT  # noqa: E402


def focused(env):
    out = subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", "window-rules/get-focused-view"], env=env, capture_output=True, text=True).stdout
    try:
        return json.loads(out)["info"]["title"]
    except (ValueError, KeyError, TypeError):
        return ""


def wf(env, method, data=None):
    out = subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method] + ([json.dumps(data)] if data else []), env=env, capture_output=True, text=True).stdout
    return json.loads(out or "null")


def windows(env, n=3):
    for i in range(n):
        subprocess.Popen(["alacritty", "--title", f"w{i}"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(1.5)
    time.sleep(1)


def ipc_desk(env):
    out = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "desk", "state"], env=env, capture_output=True, text=True).stdout
    try:
        return json.loads(out)
    except ValueError:
        return {}


def menu(env, button):
    return json.loads(ipc(env, "menu", button, "300", "250") or "[]")


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    with session("RIO", native="rio") as env:
        windows(env)
        ipc(env, "setting", "config.desktopMenuItems", json.dumps(["terminal", "hide", "close", "pin", "separator", "windows"]))
        m = menu(env, "right")
        check(m[:4] == ["New Terminal", "Hide Last Window", "Close Last Window", "Desktop Terminal…"] and m[5:] == ["w2", "w1", "w0"], f"RIO: the right button opens rio's menu {m}")
        check(menu(env, "middle") == [], "RIO: the middle button does nothing on the root")
        check(menu(env, "left") == [] and not ipc_desk(env).get("editing"), "the left button does nothing on the root, as Plasma (Edit Desktop… is in the menu)")
        subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "desk", "done"], env=env, capture_output=True)
        menu(env, "right")
        # Quickshell can raise a window only after an input event has reached one of its surfaces (a real click on the
        # menu is one). The pick below comes over IPC, so the open menu gets a key first.
        time.sleep(0.4)
        subprocess.run(["wtype", "-k", "Down", "-k", "Down"], env=env)
        check(ipc(env, "menuPick", "w0") == "true", "RIO: a window is picked from the menu")
        time.sleep(1.2)
        check(focused(env) == "w0", f"RIO: and comes to the front ({focused(env)})")
        menu(env, "right")
        ipc(env, "menuPick", "Hide Last Window")
        time.sleep(1.0)
        m = menu(env, "right")
        check("[w0]" in m, f"RIO: a hidden window stays in the menu, marked {m}")

    with session("BLACK/RED", native="bsd") as env:
        windows(env)
        m = menu(env, "right")
        check("Desktop Terminal…" in m and "Applications…" in m, f"BLACK/RED: the right button opens the desktop menu {m}")
        ipc(env, "setting", "config.desktopMiddleWindows", "true")
        ipc(env, "setting", "config.desktopLeftClick", '"none"')
        check(menu(env, "middle") == ["w2", "w1", "w0"], "BLACK/RED: the middle button lists the windows")
        check(menu(env, "left") == [] and not ipc_desk(env).get("editing"), "with desktopLeftClick none the left button does nothing")
        ipc(env, "menu", "left", "0", "0")
        check(focused(env) == "w2", "the newest window has the focus")
        ipc(env, "run", "switch:next")
        time.sleep(0.5)
        s = json.loads(ipc(env, "switcher"))
        check(s["open"] and s["index"] == 1 and s["titles"] == ["w2", "w1", "w0"], f"Alt+Tab: the list opens on the previous window {s}")
        ipc(env, "run", "switch:next")
        ipc(env, "run", "switch:prev")
        ipc(env, "run", "switch:next")
        time.sleep(0.3)
        check(json.loads(ipc(env, "switcher"))["index"] == 2, "Alt+Tab: steps move the choice both ways")
        subprocess.run(["wtype", "-k", "Return", "-k", "Return"], env=env)        # wtype drops its first key
        time.sleep(1.2)
        check(not json.loads(ipc(env, "switcher"))["open"] and focused(env) == "w0", f"Alt+Tab: the chosen window gets the focus ({focused(env)})")
        ipc(env, "run", "switch:next")
        time.sleep(0.4)
        subprocess.run(["wtype", "-k", "Escape", "-k", "Escape"], env=env)
        time.sleep(0.6)
        check(not json.loads(ipc(env, "switcher"))["open"] and focused(env) == "w0", "Alt+Tab: Esc leaves the focus where it was")

        # Alt+Tab is for this workspace, TASKS for all of them (the user, 2026-12-23)
        def workspace(n):
            out = next(v["output-id"] for v in wf(env, "window-rules/list-views") if v["title"] == "w0")
            wf(env, "vswitch/set-workspace", {"x": n, "y": 0, "output-id": out})
            time.sleep(1.2)

        def switcher():
            ipc(env, "run", "switch:next")
            time.sleep(0.4)
            seen = json.loads(ipc(env, "switcher"))
            subprocess.run(["wtype", "-k", "Escape", "-k", "Escape"], env=env)
            time.sleep(0.6)
            return seen

        workspace(1)
        check(not switcher()["open"], "Alt+Tab: nothing to list on an empty workspace")
        subprocess.Popen(["alacritty", "--title", "w9"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(2.5)
        s = switcher()
        check(s["open"] and s["titles"] == ["w9"], f"Alt+Tab: only the window of this workspace {s}")
        workspace(0)
        s = switcher()
        check(s["open"] and sorted(s["titles"]) == ["w0", "w1", "w2"], f"Alt+Tab: and back here only the three of this one {s}")
        tasks = [w["title"] for w in json.loads(subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "taskList"], env=env, capture_output=True, text=True).stdout or "[]")]
        check(set(tasks) == {"w0", "w1", "w2", "w9"}, f"TASKS lists all four {tasks}")

    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
