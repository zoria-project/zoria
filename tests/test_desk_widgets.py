#!/usr/bin/env python3
"""The desktop's widgets and its edit mode (ROADMAP Open work 7.1), in a private Wayfire session (tests/wsession.py).

    python3 tests/test_desk_widgets.py

Edit Desktop… in the desktop menu opens the edit mode (a left click does nothing, as Plasma); widgets are put on the desktop, moved, resized and removed;
they snap to the grid and to each other; the bar is set from the inspector; Undo walks it all back; the layout is kept
in settings.json; and the shell logs no warning from any of it.
"""
import json
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wsession import session, ipc  # noqa: E402
from shots import ROOT  # noqa: E402


def desk(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "desk", *args], env=env, capture_output=True, text=True).stdout.strip()


def state(env):
    return json.loads(desk(env, "state") or "{}")


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    with session("STANDARD") as env:
        check(not state(env)["editing"] and state(env)["widgets"] == [], "a new desktop has no widgets and is not being edited")
        check(json.loads(ipc(env, "menu", "left", "300", "400") or "[]") == [] and not state(env)["editing"],
              "a left click on the empty desktop does nothing (as Plasma)")
        right = json.loads(ipc(env, "menu", "right", "300", "400") or "[]")
        check("Edit Desktop…" in right, f"the desktop menu has Edit Desktop… {right}")
        ipc(env, "menuPick", "Edit Desktop…")
        time.sleep(0.5)
        check(state(env)["editing"], "and it opens the edit mode")
        time.sleep(1.0)
        clock = desk(env, "add", "clock", "100", "200")
        note = desk(env, "add", "note", "500", "200")
        s = state(env)
        check([w["kind"] for w in s["widgets"]] == ["clock", "note"] and s["selected"] == note, f"two widgets put on the desktop {s['widgets']}")
        r = json.loads(desk(env, "snap", "35", "60", "100", "100"))
        check(r["x"] % 24 == 0 and r["y"] % 24 == 0, f"a free rectangle snaps to the 24 px grid {r}")
        r = json.loads(desk(env, "snap", "403", "205", "80", "80"))
        check(r["x"] == 400, f"and to the right edge of the clock beside it {r}")
        desk(env, "move", clock, "120", "240")
        desk(env, "resize", clock, "360", "40")
        w = next(w for w in state(env)["widgets"] if w["id"] == clock)
        check((w["x"], w["y"], w["w"], w["h"]) == (120, 240, 360, 80), f"moved and resized, never below the smallest size {w}")
        before = ipc(env, "get", "config.barPosition")
        desk(env, "select", "bar")
        desk(env, "set", "barPosition", '"bottom"')
        check(ipc(env, "get", "config.barPosition") == '"bottom"' and state(env)["selected"] == "bar", "the inspector moves the bar to the bottom")
        time.sleep(1.5)
        n = state(env)["undo"]
        for _ in range(n):
            desk(env, "undo")
        s = state(env)
        check(s["widgets"] == [] and ipc(env, "get", "config.barPosition") == before and s["undo"] == 0,
              f"Undo walks back every change of this edit ({n} steps)")
        # ---- panels as data (ROADMAP Open work 7.2)
        groups = json.loads(desk(env, "barGroups") or "[]")
        check(groups == ["launcher", "workspaces", "media", "tasks", "load", "transient", "status", "tail", "end"], f"the bar starts in its old order {groups}")
        desk(env, "moveGroup", "tail", "-6")
        time.sleep(1.0)
        groups = json.loads(desk(env, "barGroups") or "[]")
        check(groups[:2] == ["launcher", "tail"] and groups[-1] == "end", f"a group moved six places to the left {groups}")
        pid = desk(env, "addPanel", "left")
        time.sleep(2.0)
        info = json.loads(desk(env, "panels"))
        area = next((v for k, v in info["areas"].items() if k.startswith(pid + "@")), None)
        check(len(info["panels"]) == 1 and info["panels"][0]["edge"] == "left" and area and area["x"] == 8 and area["h"] > 100,
              f"a floating panel stands on the left edge {info['panels']} {area}")
        desk(env, "setPanel", pid, json.dumps({"edge": "top", "float": False, "blocks": ["clock", "spacer", "cpu"]}))
        time.sleep(1.5)
        info = json.loads(desk(env, "panels"))
        area = next((v for k, v in info["areas"].items() if k.startswith(pid + "@")), None)
        check(area and area["y"] == 0 and area["x"] == 0 and area["w"] > 1000, f"moved to the top, the whole edge {area}")
        check(desk(env, "layout", "taskbar") == "true" and ipc(env, "get", "config.barPosition") == '"bottom"', "the Taskbar layout puts the bar at the bottom")
        n = state(env)["undo"]
        for _ in range(n):
            desk(env, "undo")
        time.sleep(1.0)
        info = json.loads(desk(env, "panels"))
        check(info["panels"] == [] and ipc(env, "get", "config.barPosition") == before
              and json.loads(desk(env, "barGroups") or "[]")[:2] == ["launcher", "workspaces"], f"Undo takes the panel, the layout and the order back ({n} steps)")
        desk(env, "add", "clock", "48", "96")
        desk(env, "add", "graph", "48", "300")
        desk(env, "done")
        time.sleep(2.0)
        s = state(env)
        check(not s["editing"] and len(s["widgets"]) == 2, "Done leaves the edit mode and keeps the widgets")
        saved = json.loads(next(Path(env["REVISH_WORK"]).rglob("settings.json")).read_text())
        check([w["kind"] for w in saved.get("config.desktopWidgets", [])] == ["clock", "graph"], "the layout is kept in settings.json")
        time.sleep(3.0)

    log = re.sub(r"\x1b\[[0-9;]*m", "", (ROOT / ".work/shots/wsession.log").read_text(errors="replace"))
    bad = [line for line in log.splitlines() if re.search(r"\b(WARN|ERROR)\b", line) and re.search(r"DeskWidget|DesktopEditor|DeskWidgets|UserPanel|Bar\.qml", line)]
    check(not bad, f"no warnings from the widgets or the edit mode {bad[:4]}")
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
