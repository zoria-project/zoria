#!/usr/bin/env python3
"""The window menu's wheel under a real pointer, in a private Wayfire session (its stipc plugin moves the pointer and
presses buttons; nothing reaches your desktop):

  tests/wheel_pointer.py [--shots DIR]

A middle click on a window opens that window's wheel at the pointer; a move up and to the right then a click takes Pin;
a held middle button moved down and to the right and let go takes On top (anywhere, and in the scanner); a click in the
middle puts the wheel away and changes nothing; a middle click on the shell's own bar opens no wheel. Of two windows under
the pointer the upper one gets the ring; with config.ringButton "super" a plain middle click opens nothing.
"""
import json
import math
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


def main():
    shots = sys.argv[sys.argv.index("--shots") + 1] if "--shots" in sys.argv else None
    from wsession import session
    with session("maximalist", plugins_extra=("stipc",)) as env:
        def wf(method, data=None):
            r = subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method] + ([json.dumps(data)] if data is not None else []),
                               env=env, capture_output=True, text=True)
            return json.loads(r.stdout or "null")

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True).stdout.strip()

        def state():
            return json.loads(ipc("action", "scanState") or "{}")

        def view(vid):
            return next((v for v in wf("window-rules/list-views") or [] if v.get("id") == vid), {})

        def move(x, y):
            wf("stipc/move_cursor", {"x": round(x), "y": round(y)})
            time.sleep(0.25)

        def button(name, mode="full"):
            wf("stipc/feed_button", {"combo": name, "mode": mode})
            time.sleep(0.25)

        def toward(cx, cy, degrees, distance=95):
            return cx + distance * math.cos(math.radians(degrees)), cy + distance * math.sin(math.radians(degrees))

        subprocess.Popen(["foot", "-T", "target"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(3)
        views = [v for v in wf("window-rules/list-views") or [] if v.get("role") == "toplevel" and v.get("app-id") == "foot"]
        check(len(views) == 1, "one window")
        if not views:
            return 1
        vid = views[0]["id"]
        g = views[0]["geometry"]
        cx, cy = g["x"] + g["width"] / 2, g["y"] + g["height"] / 2

        # a middle click on the window: its wheel, at the pointer
        move(cx, cy)
        button("BTN_MIDDLE")
        for _ in range(16):
            time.sleep(0.25)
            st = state()
            if st.get("menuFor"):
                break
        check(st.get("menuFor") == str(vid), f"a middle click opens that window's menu ({st.get('menuFor')!r})")
        check(abs(st.get("menuX", 0) - cx) < 3 and abs(st.get("menuY", 0) - cy) < 3, f"at the pointer ({st.get('menuX')}, {st.get('menuY')})")
        # a move up and to the right (Pin's direction), a click
        move(*toward(cx, cy, -30))
        if shots:
            subprocess.run(["grim", str(Path(shots) / "wheel-pointer.png")], env=env)
        button("BTN_LEFT")
        time.sleep(1.2)
        check(view(vid).get("sticky") is True, "moved toward Pin and clicked: the window is on every workspace")
        check(state().get("menuFor") == "", "the wheel is gone")

        # anywhere: hold the middle button on the window, move down and to the right (On top), let go
        move(cx, cy)
        button("BTN_MIDDLE", "press")
        for _ in range(12):
            time.sleep(0.25)
            if state().get("menuFor"):
                break
        move(*toward(cx, cy, 30, 60))
        move(*toward(cx, cy, 30, 110))
        button("BTN_MIDDLE", "release")
        time.sleep(1.2)
        check(view(vid).get("always-on-top") is True, "held anywhere, moved toward On top and let go: on top")
        check(state().get("menuFor") == "", "the wheel is gone after the gesture")
        wf("wm-actions/set-always-on-top", {"view_id": vid, "state": False})

        # the scanner: the same gesture
        ipc("action", "run", "ui:scanner")
        time.sleep(2.5)
        move(cx, cy)
        button("BTN_MIDDLE", "press")
        time.sleep(0.5)
        check(state().get("menuFor") == str(vid), "a middle press in the scanner puts the menu out at once")
        move(*toward(cx, cy, 30, 60))
        move(*toward(cx, cy, 30, 110))
        button("BTN_MIDDLE", "release")
        time.sleep(1.2)
        check(view(vid).get("always-on-top") is True, "held, moved toward On top and let go: the window stays on top")
        check(state().get("menuFor") == "", "the wheel is gone after the gesture")

        # a click in the middle changes nothing
        sticky_before = view(vid).get("sticky")
        move(cx, cy)
        button("BTN_MIDDLE", "press")
        button("BTN_MIDDLE", "release")                 # let go where it was pressed: the menu stays for a click
        time.sleep(0.5)
        check(state().get("menuFor") == str(vid), "let go in the middle: the menu stays")
        button("BTN_LEFT")
        time.sleep(0.8)
        check(state().get("menuFor") == "" and view(vid).get("sticky") == sticky_before, "a click in the middle puts it away, nothing done")
        ipc("action", "run", "ui:scanner")
        time.sleep(1.0)

        # the shell's own bar: no wheel there
        move(640, 20)
        button("BTN_MIDDLE")
        time.sleep(1.5)
        check(state().get("menuFor", "") == "", "a middle click on the bar opens no wheel")

        # two windows under the pointer: the ring is the upper one's, also when the one behind it is smaller (2026-12-22: the
        # ring over a large window named the small one hidden behind it)
        subprocess.Popen(["foot", "-T", "large"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(2)
        big = next((v["id"] for v in wf("window-rules/list-views") or [] if v.get("app-id") == "foot" and v["id"] != vid), None)
        check(big is not None, "a second window")
        wf("window-rules/configure-view", {"id": vid, "geometry": {"x": 400, "y": 250, "width": 400, "height": 250}})
        wf("window-rules/configure-view", {"id": big, "geometry": {"x": 200, "y": 120, "width": 900, "height": 520}})
        wf("wm-actions/set-always-on-top", {"view_id": vid, "state": False})      # the scanner's gesture above had put it there
        wf("window-rules/focus-view", {"id": big})
        time.sleep(1.5)
        for name, top in (("the large one", big), ("the small one", vid)):
            wf("window-rules/focus-view", {"id": top})
            time.sleep(0.8)
            move(600, 375)
            button("BTN_MIDDLE")
            time.sleep(1.5)
            check(state().get("menuFor") == str(top), f"with {name} on top the ring is its own ({state().get('menuFor')!r}, wanted {top})")
            ipc("action", "run", "ui:winmenu-pointer")          # a second press in the middle puts it away
            time.sleep(0.8)

        # moved to Super + middle (Settings): the setting reaches the compositor's file, and a plain click opens nothing
        work = Path(env["ZORIA_WORK"])
        ipc("action", "setting", "config.ringButton", '"super"')
        time.sleep(3)
        made = work / "config/zoria/wayfire.ini"
        check(made.is_file() and "= <super> BTN_MIDDLE" in made.read_text(), "the setting is in the compositor's file")
        ini = work / "wayfire.ini"                              # the file this private Wayfire reads
        ini.write_text(ini.read_text().replace("= BTN_MIDDLE", "= <super> BTN_MIDDLE"))
        time.sleep(1.5)
        move(600, 375)
        button("BTN_MIDDLE")
        time.sleep(1.5)
        check(state().get("menuFor", "") == "", "a plain middle click is the program's")
        wf("stipc/feed_key", {"key": "KEY_LEFTMETA", "state": True})
        button("BTN_MIDDLE")
        wf("stipc/feed_key", {"key": "KEY_LEFTMETA", "state": False})
        time.sleep(1.5)
        check(state().get("menuFor") == str(vid), f"Super and the middle button open the ring ({state().get('menuFor')!r})")
    print(f"{len(FAIL)} failed" if FAIL else "all good")
    return 1 if FAIL else 0


if __name__ == "__main__":
    sys.exit(main())
