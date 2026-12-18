#!/usr/bin/env python3
"""The desktop's widgets and its edit mode (ROADMAP Open work 7.1), in a private Wayfire session (tests/wsession.py).

    python3 tests/test_desk_widgets.py

Edit Desktop… in the desktop menu opens the edit mode (a left click does nothing, as Plasma); widgets are put on the desktop, moved, resized and removed;
they snap to the grid and to each other; the bar is set from the inspector; Undo walks it all back; the layout is kept
in settings.json; and the shell logs no warning from any of it.
Panels as data (ROADMAP 7.2): the bar and the dock are entries of the panel list, the bar moves to the left edge through it,
a chip of the status island is put in another place, and a panel of your own opens the calendar from its clock.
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


def bar(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "bar", *args], env=env, capture_output=True, text=True).stdout.strip()


def state(env):
    return json.loads(desk(env, "state") or "{}")


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    with session("STANDARD", plugins_extra=("stipc",)) as env:
        def wf(method, data):
            subprocess.run([str(ROOT / "bin/revish-helper"), "wf", method, json.dumps(data)], env=env, capture_output=True, text=True)

        def click(r):
            wf("stipc/move_cursor", {"x": r["x"] + r["w"] / 2, "y": r["y"] + r["h"] / 2})
            time.sleep(0.5)
            wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": "full"})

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
        info = json.loads(desk(env, "panels"))
        dock = ipc(env, "get", "config.desktopLayout") == '"panel+dock"'
        check([p["id"] for p in info["panels"]] == (["bar", "dock"] if dock else ["bar"]) and info["panels"][0]["edge"] == "bottom"
              and info["panels"][0]["pieces"] is True and info["panels"][0]["style"] == json.loads(ipc(env, "get", "config.barStyle")),
              f"the bar (and the dock, where the preset has one) are entries of the panel list, as the preset has them {info['panels']}")
        pid = desk(env, "addPanel", "left")
        time.sleep(2.0)
        info = json.loads(desk(env, "panels"))
        mine = [p for p in info["panels"] if p["kind"] == "panel"]
        area = next((v for k, v in info["areas"].items() if k.startswith(pid + "@")), None)
        check(len(mine) == 1 and mine[0]["edge"] == "left" and area and area["x"] == 8 and area["h"] > 100,
              f"a floating panel stands on the left edge {mine} {area}")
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
        check([p for p in info["panels"] if p["kind"] == "panel"] == [] and ipc(env, "get", "config.barPosition") == before
              and json.loads(desk(env, "barGroups") or "[]")[:2] == ["launcher", "workspaces"], f"Undo takes the panel, the layout and the order back ({n} steps)")
        # ---- the bar on the left edge, through its entry in the panel list (ROADMAP 7.2)
        desk(env, "setPanel", "bar", json.dumps({"edge": "left"}))
        time.sleep(2.5)
        frame = json.loads(desk(env, "barFrame") or "{}")
        info = json.loads(desk(env, "panels"))
        check(ipc(env, "get", "config.barPosition") == '"left"' and info["panels"][0]["edge"] == "left"
              and frame.get("edge") == "left" and frame["h"] > 600 and 40 <= frame["w"] <= 220 and frame["keeps"] >= frame["thick"],
              f"the bar moved to the left edge: a column with room kept beside it {frame}")
        groups = json.loads(desk(env, "barGroups") or "[]")
        check(groups[:2] == ["launcher", "workspaces"] and "status" in groups, f"its groups stand in a column, in their order {groups}")
        pid = desk(env, "addPanel", "left")
        time.sleep(2.0)
        info = json.loads(desk(env, "panels"))
        area = next((v for k, v in info["areas"].items() if k.startswith(pid + "@")), None)
        check(area and area["x"] >= frame["keeps"], f"a panel of your own on the left edge stands beside the bar {area} {frame}")
        bar(env, "popup", "calendar")
        time.sleep(1.5)
        anchor = json.loads(bar(env, "anchor", "calendar") or "{}")
        check(anchor.get("position") == "left" and anchor.get("x", 9999) < frame["w"], f"the bar's calendar hangs from its clock on the left edge {anchor}")
        bar(env, "popup", "calendar")
        time.sleep(0.5)
        # ---- a chip of the status island in another place
        chips = json.loads(desk(env, "statusChips") or "[]")
        check(chips == ["net", "bt", "vol", "mic", "bat", "kbd", "clip", "shot", "nite", "tray"], f"the status island starts in its old order {chips}")
        desk(env, "moveChip", "bat", "-3")
        time.sleep(1.0)
        chips = json.loads(desk(env, "statusChips") or "[]")
        check(chips[:3] == ["net", "bat", "bt"] and json.loads(ipc(env, "get", "config.barStatusOrder"))[:3] == ["net", "bat", "bt"],
              f"the battery moved three places to the left, on the bar and in the settings {chips}")
        n = state(env)["undo"]
        for _ in range(n):
            desk(env, "undo")
        time.sleep(1.5)
        info = json.loads(desk(env, "panels"))
        check(ipc(env, "get", "config.barPosition") == before and [p for p in info["panels"] if p["kind"] == "panel"] == []
              and json.loads(desk(env, "statusChips") or "[]")[:3] == ["net", "bt", "vol"]
              and json.loads(desk(env, "barFrame") or "{}").get("edge") == json.loads(before),
              f"Undo takes the bar back to its edge, the chip to its place and the panel away ({n} steps)")
        desk(env, "add", "clock", "48", "96")
        desk(env, "add", "graph", "48", "300")
        desk(env, "done")
        time.sleep(2.0)
        s = state(env)
        check(not s["editing"] and len(s["widgets"]) == 2, "Done leaves the edit mode and keeps the widgets")
        saved = json.loads(next(Path(env["REVISH_WORK"]).rglob("settings.json")).read_text())
        check([w["kind"] for w in saved.get("config.desktopWidgets", [])] == ["clock", "graph"], "the layout is kept in settings.json")
        # ---- out of the edit mode: the calendar from the clock of a panel of your own, hung from that panel (ROADMAP 7.2)
        pid = desk(env, "addPanel", "top")
        desk(env, "setPanel", pid, json.dumps({"edge": "top", "float": True, "blocks": ["launcher", "clock", "vol"]}))
        time.sleep(2.0)
        r = json.loads(desk(env, "panelBlock", pid, "clock") or "null")
        check(bool(r), f"the panel says where its clock is {r}")
        click(r)
        time.sleep(1.5)
        pop = json.loads(desk(env, "panelPopup", pid))
        area = pop["area"] or {}
        check(pop["popup"] == "calendar" and pop["from"] == pid and pop["shown"] == "calendar"
              and pop["anchor"].get("from") == pid and pop["anchor"].get("position") == "top"
              and area and area["x"] <= pop["anchor"]["x"] <= area["x"] + area["w"],
              f"opens the calendar from that panel, under its clock {pop}")
        click(r)
        time.sleep(1.0)
        pop = json.loads(desk(env, "panelPopup", pid))
        check(pop["popup"] == "" and pop["shown"] == "", f"and a second click closes it {pop}")
        desk(env, "removePanel", pid)
        time.sleep(1.0)
        time.sleep(3.0)

    log = re.sub(r"\x1b\[[0-9;]*m", "", (ROOT / ".work/shots/wsession.log").read_text(errors="replace"))
    bad = [line for line in log.splitlines() if re.search(r"\b(WARN|ERROR)\b", line) and re.search(r"DeskWidget|DesktopEditor|DeskWidgets|UserPanel|Bar\.qml", line)]
    check(not bad, f"no warnings from the widgets or the edit mode {bad[:4]}")
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
