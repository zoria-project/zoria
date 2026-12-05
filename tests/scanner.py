#!/usr/bin/env python3
"""The window scanner and the window menu in a private session (never the desktop you are in).

  tests/scanner.py hyprland|wayfire|labwc [--shots DIR]

Two terminals, one spinning; the scanner must see both where they are, the spinning one as the costliest, and the
menu must do what it says on the compositor's own windows: Hyprland float (from the menu's key), pin, unpin, move,
kill, close; Wayfire pin, on top, maximise, move, close; labwc a list, a menu with Close and Maximize only, no Kill.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from shots import ROOT  # noqa: E402

FAIL = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        FAIL.append(what)


def run(comp, shots=None):
    if comp == "hyprland":
        from hsession import session
        ctx = session("maximalist", lua=True)
    elif comp == "wayfire":
        from wsession import session
        ctx = session("maximalist")
    else:
        from lsession import session
        ctx = session("slab-workspace")
    with ctx as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True).stdout.strip()

        def state():
            return json.loads(ipc("action", "scanState") or "{}")

        def shot(name):
            if shots:
                subprocess.run(["grim", str(Path(shots) / f"{comp}-{name}.png")], env=env)

        def foot(title, *cmd):
            subprocess.Popen(["foot", "-T", title, *cmd], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

        foot("calm")
        time.sleep(1.5)
        foot("busy", "sh", "-c", "while :; do :; done")
        time.sleep(2.5)
        ipc("action", "run", "ui:scanner")
        time.sleep(3.0)
        st = state()
        wins = st.get("windows", [])
        check(st.get("scanner") and st.get("ready"), "the scanner opens and reads")
        check(len(wins) == 2, f"it sees both windows ({len(wins)})")
        if comp != "labwc":
            check(all(w["w"] > 100 and w["h"] > 100 and w["pid"] > 0 for w in wins), "each with a place and a process")
            check(st.get("heaviest") and max(wins, key=lambda w: w["cpu"] or 0)["id"] == st["heaviest"], "the spinning one is the costliest")
        else:
            check(st.get("backend") == "names" and not st["can"]["kill"], "labwc: a list, and no Kill on a guess")
        shot("scan")
        calm = min(wins, key=lambda w: w["cpu"] or 0) if wins else None
        busy = max(wins, key=lambda w: w["cpu"] or 0) if wins else None

        if comp == "hyprland":
            def clients():
                return {c["address"]: c for c in json.loads(subprocess.run(["hyprctl", "clients", "-j"], env=env, capture_output=True, text=True).stdout) if c["class"] == "foot"}
            ipc("action", "run", "ui:scanner")
            time.sleep(1.0)
            ipc("action", "run", "ui:winmenu")                # the focused window's menu, from the key
            time.sleep(1.5)
            st = state()
            check(st.get("menuFor") in clients(), "Super+Alt+I opens the focused window's menu")
            shot("menu")
            target = st.get("menuFor")
            subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-k", "f"], env=env, capture_output=True)
            time.sleep(1.2)
            check(clients().get(target, {}).get("floating") is True and state().get("menuFor") == "", "F floats it and the menu goes")
            ipc("action", "run", "ui:scanner")
            time.sleep(1.5)
            ipc("action", "scanAct", "pin", target, "")
            time.sleep(1.2)
            check(clients().get(target, {}).get("pinned") is True, "pin")
            ipc("action", "scanAct", "pin", target, "")
            time.sleep(1.2)
            check(clients().get(target, {}).get("pinned") is False, "unpin")
            other = [a for a in clients() if a != target][0]
            ipc("action", "scanAct", "move", other, "3")
            time.sleep(1.2)
            check(clients().get(other, {}).get("workspace", {}).get("id") == 3, "move to workspace 3")
            ipc("action", "scanAct", "kill", target, "")
            time.sleep(3.0)
            check(target not in clients(), "kill")
        elif comp == "wayfire":
            def views():
                r = subprocess.run([str(ROOT / "bin/revish-helper"), "wf", "window-rules/list-views"], env=env, capture_output=True, text=True)
                return {str(v["id"]): v for v in json.loads(r.stdout) if v.get("role") == "toplevel"}
            vid = calm["id"]
            ipc("action", "scanMenu", vid, str(calm["x"] + 200), str(calm["y"] + 200))
            time.sleep(1.0)
            check(state().get("menuFor") == vid, "a menu for a window from the scanner")
            shot("menu")
            for key, field, want in (("pin", "sticky", True), ("pin", "sticky", False), ("top", "always-on-top", True), ("top", "always-on-top", False)):
                ipc("action", "scanAct", key, vid, "")
                time.sleep(1.5)
                check(views().get(vid, {}).get(field) is want, f"{key} -> {field} {want}")
            ipc("action", "scanAct", "maximize", vid, "")
            time.sleep(1.5)
            check(views().get(vid, {}).get("geometry", {}).get("width") == 1280, "maximize")
            ipc("action", "scanAct", "move", vid, "2")
            time.sleep(1.5)
            check(views().get(vid, {}).get("geometry", {}).get("x", 0) >= 1280, "move to workspace 2")
            ipc("action", "scanAct", "close", busy["id"], "")
            time.sleep(1.5)
            check(busy["id"] not in views(), "close")
        else:
            ipc("action", "run", "ui:scanner")
            time.sleep(1.0)
            ipc("action", "run", "ui:winmenu")
            time.sleep(2.0)
            check(state().get("menuFor", "") != "", "Super+Alt+I opens a menu")
            shot("menu")
        if state().get("menuFor"):
            ipc("action", "run", "ui:winmenu")               # the same key puts the menu away
            time.sleep(0.5)
        if state().get("scanner"):
            ipc("action", "run", "ui:scanner")
        time.sleep(1.5)
        st = state()
        check(not st.get("wanted") and not st.get("ready"), "closed, it stops reading")


def main():
    comp = sys.argv[1] if len(sys.argv) > 1 else "hyprland"
    shots = sys.argv[sys.argv.index("--shots") + 1] if "--shots" in sys.argv else None
    run(comp, shots)
    print(f"{len(FAIL)} failed" if FAIL else "all good")
    return 1 if FAIL else 0


if __name__ == "__main__":
    sys.exit(main())
