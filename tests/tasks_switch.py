#!/usr/bin/env python3
"""TASKS, the window list (ROADMAP 63), in a private session: it says which workspace each window is on, and choosing a
window on another workspace goes there and focuses that very window, two windows of one application included.

    python3 tests/tasks_switch.py [hyprland|wayfire]      default: wayfire
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from dockperworkspace import Hyprland, Wayfire, call  # noqa: E402

SHOTS = ROOT / ".work/shots"


def main():
    name = (sys.argv[1:] or ["wayfire"])[0]
    comp = {"hyprland": Hyprland, "wayfire": Wayfire}[name]
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what, flush=True)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    with comp.session("STANDARD", {}) as env:
        def tasks():
            return json.loads(call(env, "taskList") or "[]")

        def active():
            return next((w["title"] for w in json.loads(call(env, "windowList") or "[]") if w["active"]), "")

        def current():
            if name == "hyprland":
                return str(json.loads(comp.hypr(env, "activeworkspace", "-j"))["id"])
            return next(l.split()[1] for l in comp.wf(env, "state").splitlines() if l.startswith("CUR"))

        def press(key):
            subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-k", key], env=env, capture_output=True)   # the first key of a wtype call is lost

        def panel(what):
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "panel", what, "windows"], env=env, capture_output=True, text=True)
            time.sleep(1.5)

        # two windows of one application on workspace 1, a third on workspace 3
        for number, title in ((1, "first note"), (1, "second note"), (3, "far away")):
            comp.workspace(env, number)
            subprocess.Popen(["alacritty", "--title", title, "--class", "notes" if number == 1 else "far"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(2.5)
        comp.workspace(env, 2)                                   # an empty workspace: nothing is active here
        panel("open")
        for _ in range(30):                                      # a terminal can take longer to map on a busy machine
            rows = tasks()
            where = {r["title"]: r["place"] for r in rows}
            if len(where) >= 3:
                break
            time.sleep(0.5)
        check(sorted(where) == ["far away", "first note", "second note"], f"every window of every workspace is listed ({sorted(where)})")
        check(where.get("first note") == "1" and where.get("second note") == "1" and where.get("far away") == "3", f"each with the workspace it is on ({where})")
        check(len({r["app"] for r in rows if r["title"].endswith("note")}) == 1, "two of them are one application, told apart by their titles")
        subprocess.run(["grim", str(SHOTS / f"tasks-{name}.png")], env=env)

        row = next(i for i, r in enumerate(rows) if r["title"] == "first note") + 1
        press(str(row))                                           # a digit goes there at once
        time.sleep(2.5)
        check(current() == "1" and active() == "first note", f"choosing a window on another workspace goes there and focuses it (workspace {current()}, active {active()!r})")
        panel("open")
        rows = tasks()
        check(rows and rows[0]["title"] != "first note" and all(r["title"] != "first note" for r in rows), "the window you are in is not offered")
        row = next(i for i, r in enumerate(rows) if r["title"] == "far away") + 1
        press(str(row))
        time.sleep(2.5)
        check(current() == "3" and active() == "far away", f"and on to the third workspace (workspace {current()}, active {active()!r})")
        panel("open")
        rows = tasks()
        check(rows and rows[0]["title"] == "first note", f"the window you came from is first ({[r['title'] for r in rows]})")
        press("Escape")
    print(f"tasks ({name}): " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
