#!/usr/bin/env python3
"""Edit Desktop's small pictures, shelf and keyboard, in a private Wayfire session: what is typed is found, a tile is carried
to the desktop, onto the bar and to an edge, the pictures do what they show, and the arrows, Tab and Delete do the same.

    python3 tests/edit_shelf.py [PRESET] [--shots DIR]
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from wsession import ipc, session  # noqa: E402

args = sys.argv[1:]
SHOTS = Path(args[args.index("--shots") + 1]) if "--shots" in args else None
PRESET = args[0] if args and not args[0].startswith("--") else "GHOST"


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what, flush=True)
        if not ok:
            fails.append(what)

    with session(PRESET, plugins_extra=("stipc",), ini_extra="[output:HEADLESS-1]\nmode = 1920x1080\n") as env:
        def call(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "desk", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def wf(method, data):
            subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method, json.dumps(data)], env=env, capture_output=True, text=True, timeout=20)

        def shot(name):
            if SHOTS:
                time.sleep(0.3)
                subprocess.run(["grim", str(SHOTS / f"shelf-{PRESET}-{name}.png")], env=env)

        def config(key):
            return json.loads(ipc(env, "get", "config." + key) or "null")

        def stands(panel):
            return json.loads(call("blocks", panel) or "null")

        def windows(app):
            seen = subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", "window-rules/list-views", "{}"], env=env, capture_output=True, text=True, timeout=20).stdout
            return [v["geometry"] for v in json.loads(seen) if v.get("app-id") == app]

        # the outline of the dock is where its window really is (it is the lowest "dock" window that is not the bar)
        def dock_true():
            d, bar = stands("dock"), stands("bar")
            if not d:
                return True, None
            real = [g for g in windows("dock") if abs(g["y"] - bar["area"]["y"]) > 12 and g["y"] > 500]
            low = max((g["y"] + g["height"] for g in real), default=0)
            return bool(real) and 0 <= low - d["area"]["y"] - d["area"]["h"] <= 14, (d["area"], real)

        def names(panel):
            return [b["name"] for b in stands(panel)["blocks"]]

        def part(name):
            r = json.loads(call("part", name) or "null")
            return (r["x"] + r["w"] / 2, r["y"] + r["h"] / 2) if r else None

        def state():
            return json.loads(call("state"))

        def to(x, y):
            wf("stipc/move_cursor", {"x": x, "y": y})
            time.sleep(0.12)

        def button(mode):
            wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": mode})
            time.sleep(0.15)

        def click(p):
            to(*p)
            button("full")
            time.sleep(0.5)

        def key(*names, held=""):
            for name in names:
                if held:
                    wf("stipc/feed_key", {"key": held, "state": True})
                wf("stipc/feed_key", {"key": name, "state": True})
                wf("stipc/feed_key", {"key": name, "state": False})
                if held:
                    wf("stipc/feed_key", {"key": held, "state": False})
                time.sleep(0.12)
            time.sleep(0.4)

        def carry(a, b, name=""):
            to(*a)
            button("press")
            for i in range(1, 6):
                to(a[0] + (b[0] - a[0]) * i / 5, a[1] + (b[1] - a[1]) * i / 5)
            to(*b)
            time.sleep(0.5)
            if name:
                shot(name)
            button("release")
            time.sleep(0.6)

        time.sleep(2)
        call("edit")
        time.sleep(1.2)
        s = state()
        check(s["editing"] and s["selected"] == "bar", "it opens with the bar selected")
        p = part("strip autohide")
        check(bool(p) and bool(part("tile clock")), "its small pictures and the shelf are there")
        to(*p)
        time.sleep(0.4)
        shot("open")

        # the pictures
        click(p)
        check(config("barVisibility") == "autohide", "the picture of a hiding bar makes it hide")
        call("done")
        to(960, 700)
        time.sleep(1.8)
        gone = subprocess.run(["grim", "-g", "0,0 1920x60", "-t", "ppm", "-"], env=env, capture_output=True).stdout
        to(960, 1)
        time.sleep(1.2)
        back = subprocess.run(["grim", "-g", "0,0 1920x60", "-t", "ppm", "-"], env=env, capture_output=True).stdout
        differs = sum(abs(a - b) > 40 for a, b in zip(gone[20::97], back[20::97])) / max(1, len(gone[20::97]))
        check(differs > 0.03, f"out of the edit mode it hides, and touching the edge brings it back ({differs:.3f} of the strip changed)")
        call("edit")
        time.sleep(1)
        click(part("strip always"))
        pieces = config("barIslands")
        click(part("strip pieces"))
        check(config("barIslands") is not pieces, "in pieces, or whole again")
        call("undo")
        click(part("strip copy"))
        copy = config("userPanels")
        check(len(copy) == 1 and copy[0]["edge"] == "bottom" and "clock" in copy[0]["blocks"] and state()["selected"] == "panel:p1", f"a copy of the bar across the screen {copy}")
        time.sleep(0.8)
        d, c = stands("dock"), stands("p1")
        check(not d or d["area"]["y"] + d["area"]["h"] <= c["area"]["y"], f"the dock stands above a panel put on its edge {d and d['area']} {c['area']}")
        check(*(lambda t: (t[0], f"and is where its outline is {t[1]}"))(dock_true()))
        shot("copy")
        call("select", "dock")
        time.sleep(0.4)
        if part("strip always"):
            click(part("strip always"))
            time.sleep(0.8)
            real = next(iter(windows("zoria-userpanel")), None)
            p1 = stands("p1")["area"]
            check(bool(real) and abs(real["y"] - p1["y"]) < 3, f"and the panel stays on the edge with a dock that keeps its room {real} {p1}")
            call("undo")
        call("select", "panel:p1")
        time.sleep(0.4)
        click(part("strip gone"))
        check(config("userPanels") == [], "and the bin takes it away")
        call("select", "bar")
        time.sleep(0.4)
        click(part("strip gone"))
        time.sleep(0.8)
        check(config("barOff") is True and stands("bar") is None and part("tile thebar") is not None or config("barOff") is True and stands("bar") is None, "the bar itself can be put away")
        key("KEY_T", "KEY_H", "KEY_E", "KEY_SPACE", "KEY_B", "KEY_A", "KEY_R")
        check(bool(part("tile thebar")), "typing finds it on the shelf")
        key("KEY_ENTER")
        time.sleep(1)
        check(config("barOff") is False and bool(stands("bar")), "and Enter brings it back")

        # the shelf
        key("KEY_N", "KEY_O", "KEY_T", "KEY_E")
        shot("typed")
        check(bool(part("tile note")) and not part("tile clock"), "letters look for a tile")
        key("KEY_ESC")
        check(bool(part("tile clock")) and state()["editing"], "Esc clears them first")
        carry(part("tile clock"), (500, 400), "desktop")
        w = state()["widgets"]
        check(len(w) == 1 and w[0]["kind"] == "clock" and abs(w[0]["x"] + w[0]["w"] / 2 - 500) < 30, f"a clock carried onto the desktop {w}")
        n = names("bar")
        call("undo")
        if "nite" in n:
            r = next(b for b in stands("bar")["blocks"] if b["name"] == "nite")
            carry((r["x"] + r["w"] / 2, r["y"] + r["h"] / 2), (900, 500))
        key("KEY_N", "KEY_I", "KEY_G", "KEY_H", "KEY_T")
        a = stands("bar")["area"]
        carry(part("tile nite"), (960, a["y"] + a["h"] / 2), "bar")
        check("nite" in config("barMiddle") and "nite" in names("bar"), f"a tile carried into the middle of the bar {config('barMiddle')}")
        key("KEY_ESC", "KEY_P", "KEY_A", "KEY_N", "KEY_E", "KEY_L")
        carry(part("tile newpanel"), (1880, 540), "panel")
        p = config("userPanels")
        check(len(p) == 1 and p[0]["edge"] == "right" and p[0]["align"] == "center", f"a panel carried to the right edge {p}")
        key("KEY_ESC")

        # the keyboard
        call("select", "bar")
        order = names("bar")
        key("KEY_TAB")
        first = state()["block"]
        check(first and first["panel"] == "bar", f"Tab goes to the first block {first}")
        key("KEY_RIGHT")
        now = names("bar")
        check(first["name"] in config("barMiddle") or now.index(first["name"]) == order.index(first["name"]) + 1, f"an arrow moves it one place, or into the middle when that is next {now[:4]} {config('barMiddle')}")
        key("KEY_DELETE")
        check(first["name"] not in names("bar"), "Delete takes it off")
        key("KEY_Z", held="KEY_LEFTCTRL")
        check(first["name"] in names("bar"), "Ctrl+Z brings it back")
        call("select", "bar")
        time.sleep(0.3)
        key("KEY_DOWN")
        time.sleep(0.8)
        check(config("barPosition") == "bottom", "with the bar selected an arrow sends it to that edge")
        to(*part("strip autohide"))
        d, p = stands("dock"), part("strip always")
        check(not d or p[1] + 30 <= d["area"]["y"], f"the pictures do not lie on the dock {p} {d and d['area']}")
        check(*(lambda t: (t[0], f"the dock is where its outline is above a bar at the bottom {t[1]}"))(dock_true()))
        shot("bottom")
        key("KEY_ESC")
        time.sleep(0.5)
        check(not state()["editing"], "Esc is done")

    log = (ROOT / ".work/shots/wsession.log").read_text(errors="replace")
    bad = [ln[:240] for ln in log.splitlines() if ("WARN" in ln or "ERROR" in ln)
           and any(w in ln for w in ("desktop/Edit", "DesktopEditor", "DeskWidget", "Bar.qml", "BarEdge", "barLayout", "UserPanel", "PanelBlock", "PanelPopups", "Dock.qml", "Island"))]
    check(not bad, f"no warnings from it {bad[:6]}")
    print("PASS" if not fails else f"{len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
