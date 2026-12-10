#!/usr/bin/env python3
"""Getting around with the keyboard (ROADMAP 65), in private sessions; nothing reaches your desktop.

    python3 tests/nav_keys.py [wayfire|hyprland]      default: wayfire

Wayfire (keys pressed for real through its stipc plugin): Super+Ctrl+Arrows go to the neighbouring workspace in the
grid and round the edge to the far side (unless wrapping is switched off), with Shift the window in front is taken along; Super+Shift+Left / Right put a stacking window on that half of the
screen, Up fills the screen, Down gives it its own size back; Super+Arrows move the focus where the plugin for it is
there. Hyprland (a nested one runs no binding for a test's keys, so each dispatcher the adapter writes is run by
Hyprland itself): the neighbouring workspace, the window taken along, focus and move by direction.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402

fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def wayfire():
    from wsession import session
    with session("standard", plugins_extra=("stipc",)) as env:
        def wf(method, data=None):
            r = subprocess.run([str(ROOT / "bin/revish-helper"), "wf", method] + ([json.dumps(data)] if data is not None else []), env=env, capture_output=True, text=True)
            try:
                return json.loads(r.stdout or "null")
            except ValueError:
                return r.stdout.strip()

        def chord(*keys):
            for k in keys:
                wf("stipc/feed_key", {"key": k, "state": True})
            for k in reversed(keys):
                wf("stipc/feed_key", {"key": k, "state": False})
            time.sleep(1.4)

        def current():
            out = subprocess.run([str(ROOT / "bin/revish-helper"), "wf", "state"], env=env, capture_output=True, text=True).stdout
            return next((int(l.split()[1]) for l in out.splitlines() if l.startswith("CUR")), 0)

        def win():
            return next((v for v in wf("window-rules/list-views") or [] if v.get("type") == "toplevel" and v.get("app-id") == "foot"), None)

        def where():
            out = json.loads(subprocess.run([str(ROOT / "bin/revish-helper"), "wf", "where"], env=env, capture_output=True, text=True).stdout or "[]")
            return next((v[2] for v in out if v[0] == "foot"), 0)

        ini = "".join(p.read_text() for p in list(Path(env["XDG_CONFIG_HOME"]).rglob("wayfire.ini")) + list(Path(env["REVISH_WORK"]).parent.glob("wayfire.ini")) + list(Path(env["REVISH_WORK"]).glob("wayfire.ini")))
        check("binding_left = <super> <ctrl> KEY_LEFT" in ini and "with_win_right = <super> <ctrl> <shift> KEY_RIGHT" in ini
              and "binding_down = <super> <ctrl> KEY_DOWN" in ini, "Wayfire's file has the neighbouring-workspace keys, four ways")
        check("wraparound = true" in ini, "and wraps around at the edge of the grid")
        if "[focus-change]" in ini:
            check("<super> <alt> KEY_LEFT" in ini, "Super+Alt+Arrows move the focus as well")
        slot = next((l for l in ini.splitlines() if l.startswith("slot_l = ")), "")
        check("<super> KEY_LEFT" in slot and "<super> <shift> KEY_LEFT" in slot and "restore = " in ini, f"and the half-screen keys for stacking windows, Super+Arrows among them ({slot})")
        focus_line = next((l for l in ini.splitlines() if l.startswith("left = ")), "")
        check("<super> KEY_LEFT" not in focus_line.replace("<super> <alt> KEY_LEFT", ""), f"Super+Left is not the focus key as well ({focus_line or 'no focus line'})")
        subprocess.Popen(["foot", "-T", "one"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        t0 = time.time()
        while not win() and time.time() - t0 < 15:
            time.sleep(0.3)
        time.sleep(1.5)
        check(win() is not None and current() == 1, "a window is up on workspace 1")

        chord("KEY_LEFTMETA", "KEY_LEFTCTRL", "KEY_RIGHT")
        check(current() == 2 and where() == 1, f"Super+Ctrl+Right: workspace 2, the window stays on 1 (workspace {current()}, window on {where()})")
        chord("KEY_LEFTMETA", "KEY_LEFTCTRL", "KEY_LEFT")
        check(current() == 1, f"Super+Ctrl+Left: back on workspace 1 ({current()})")
        chord("KEY_LEFTMETA", "KEY_LEFTCTRL", "KEY_LEFTSHIFT", "KEY_RIGHT")
        check(current() == 2 and where() == 2, f"with Shift the window comes along (workspace {current()}, window on {where()})")
        chord("KEY_LEFTMETA", "KEY_LEFTCTRL", "KEY_LEFTSHIFT", "KEY_LEFT")
        check(current() == 1 and where() == 1, f"and back again (workspace {current()}, window on {where()})")

        # the grid here is two by two: 1 2 / 3 4
        def wrap(to):
            subprocess.run([str(ROOT / "bin/revish-helper"), "input", "set", "workspaceWrap", to], env=env, capture_output=True, text=True, timeout=30)
            written = "".join(p.read_text() for p in Path(env["XDG_CONFIG_HOME"]).rglob("wayfire.ini"))
            line = "wraparound = " + ("true" if to == "on" else "false")
            check(line in written, f"the setting reaches Wayfire's file ({line})")
            # (this session's Wayfire reads its own copy of the file: hand it the same line)
            for own in list(Path(env["REVISH_WORK"]).parent.glob("wayfire.ini")) + list(Path(env["REVISH_WORK"]).glob("wayfire.ini")):
                own.write_text(own.read_text().replace("wraparound = true", line).replace("wraparound = false", line))
            time.sleep(2.5)

        chord("KEY_LEFTMETA", "KEY_LEFTCTRL", "KEY_DOWN")
        check(current() == 3, f"Super+Ctrl+Down: the workspace below ({current()})")
        chord("KEY_LEFTMETA", "KEY_LEFTCTRL", "KEY_DOWN")
        check(current() == 1, f"down again at the bottom: round to the top ({current()})")
        chord("KEY_LEFTMETA", "KEY_LEFTCTRL", "KEY_LEFT")
        check(current() == 2, f"left at the left edge: round to the right end of the row ({current()})")
        chord("KEY_LEFTMETA", "KEY_LEFTCTRL", "KEY_RIGHT")
        check(current() == 1, f"and right from there: round to the start ({current()})")
        wrap("off")
        chord("KEY_LEFTMETA", "KEY_LEFTCTRL", "KEY_LEFT")
        check(current() == 1, f"wrapping switched off: left at the edge stays ({current()})")
        wrap("on")
        chord("KEY_LEFTMETA", "KEY_LEFTCTRL", "KEY_LEFT")
        check(current() == 2, f"and on again: round it goes ({current()})")
        chord("KEY_LEFTMETA", "KEY_LEFTCTRL", "KEY_LEFT")

        out = wf("window-rules/list-outputs")[0]["geometry"]
        own = dict(win()["geometry"])
        chord("KEY_LEFTMETA", "KEY_LEFTSHIFT", "KEY_LEFT")
        g = win()["geometry"]
        check(g["x"] <= 20 and abs(g["width"] - out["width"] / 2) < 60 and g["height"] > out["height"] * 0.7, f"Super+Shift+Left: the left half ({g})")
        chord("KEY_LEFTMETA", "KEY_LEFTSHIFT", "KEY_RIGHT")
        g = win()["geometry"]
        check(abs(g["x"] - out["width"] / 2) < 60 and abs(g["width"] - out["width"] / 2) < 60, f"Super+Shift+Right: the right half ({g})")
        chord("KEY_LEFTMETA", "KEY_LEFTSHIFT", "KEY_UP")
        g = win()["geometry"]
        check(g["width"] > out["width"] * 0.9, f"Super+Shift+Up: the whole screen ({g})")
        chord("KEY_LEFTMETA", "KEY_LEFTSHIFT", "KEY_DOWN")
        g = win()["geometry"]
        check(abs(g["width"] - own["width"]) < 30 and abs(g["height"] - own["height"]) < 30, f"Super+Shift+Down: its own size again ({g}, was {own})")
        # the same with Super and the arrow alone (the user, 2026-12-10)
        chord("KEY_LEFTMETA", "KEY_LEFT")
        g = win()["geometry"]
        check(g["x"] <= 20 and abs(g["width"] - out["width"] / 2) < 60, f"Super+Left: the left half ({g})")
        chord("KEY_LEFTMETA", "KEY_RIGHT")
        g = win()["geometry"]
        check(abs(g["x"] - out["width"] / 2) < 60 and abs(g["width"] - out["width"] / 2) < 60, f"Super+Right: the right half ({g})")
        chord("KEY_LEFTMETA", "KEY_UP")
        g = win()["geometry"]
        check(g["width"] > out["width"] * 0.9, f"Super+Up: the whole screen ({g})")
        chord("KEY_LEFTMETA", "KEY_DOWN")
        g = win()["geometry"]
        check(abs(g["width"] - own["width"]) < 30 and abs(g["height"] - own["height"]) < 30, f"Super+Down: its own size again ({g})")


def hyprland():
    from hsession import session
    with session("standard", lua=True) as env:
        def hypr(*a):
            return subprocess.run(["hyprctl", *a], env=env, capture_output=True, text=True).stdout.strip()

        def do(dispatcher):                             # a dispatcher, or a function that works one out
            out = hypr("eval", f"({dispatcher})()" if dispatcher.startswith("function()") else f"hl.dispatch({dispatcher})")
            time.sleep(1.0)
            return out

        def workspace():
            return json.loads(hypr("activeworkspace", "-j"))["id"]

        def client(title):
            return next((c for c in json.loads(hypr("clients", "-j") or "[]") if c["title"] == title), None)

        conf = "".join(p.read_text() for p in Path(env["XDG_CONFIG_HOME"]).rglob("revish*.lua"))
        lines = {k: next((l for l in conf.splitlines() if l.startswith(f'hl.bind("{k}"')), "") for k in
                 ("SUPER + CTRL + left", "SUPER + CTRL + right", "SUPER + CTRL + SHIFT + left", "SUPER + CTRL + SHIFT + right", "SUPER + left", "SUPER + SHIFT + right", "SUPER + CTRL + down", "SUPER + ALT + left")}
        check(all(lines.values()), f"Hyprland's file binds them all ({[k for k, v in lines.items() if not v]} missing)")
        check(hypr("configerrors") == "", "and Hyprland takes the file without a complaint")

        def dispatcher(key):                          # hl.bind("KEY", DISPATCHER)
            line = lines[key]
            return line[line.index(", ") + 2:-1] if line else "nil"

        # the nested Hyprland runs a bare file: give it the function the bindings call
        block = conf[conf.index("function revish_place("):]
        block = block[:block.index("\nend\n") + 5]
        check("local cols, rows, wrap = 2, 2, true" in block, "the grid is two by two and wraps around")
        part = Path(env["XDG_STATE_HOME"]) / "place.lua"

        def give(text):
            part.write_text(text)
            hypr("eval", f'dofile("{part}")')

        give(block)
        for title in ("one", "two"):
            subprocess.Popen(["alacritty", "--title", title, "--class", title], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(2.5)
        start = workspace()
        do(dispatcher("SUPER + CTRL + right"))
        check(workspace() == start + 1, f"the next workspace ({start} -> {workspace()})")
        do(dispatcher("SUPER + CTRL + right"))
        check(workspace() == start, f"right again at the edge: round to the start of the row ({workspace()})")
        do(dispatcher("SUPER + CTRL + down"))
        check(workspace() == start + 2, f"down: the workspace below ({workspace()})")
        do(dispatcher("SUPER + CTRL + down"))
        check(workspace() == start, f"down again: round to the top ({workspace()})")
        do(dispatcher("SUPER + CTRL + left"))
        check(workspace() == start + 1, f"left at the edge: the right end of the row ({workspace()})")
        give(block.replace("2, 2, true", "2, 2, false"))
        do(dispatcher("SUPER + CTRL + right"))
        check(workspace() == start + 1, f"wrapping off: right at the edge stays ({workspace()})")
        give(block)
        do(dispatcher("SUPER + CTRL + left"))
        check(workspace() == start, f"and the workspace on the left ({workspace()})")
        do(dispatcher("SUPER + CTRL + SHIFT + right"))
        check(workspace() == start + 1 and client("two")["workspace"]["id"] == start + 1 and client("one")["workspace"]["id"] == start,
              f"the window in front is taken along, the other stays (workspace {workspace()}, two on {client('two')['workspace']['id']})")
        do(dispatcher("SUPER + CTRL + SHIFT + left"))
        check(client("two")["workspace"]["id"] == start, "and brought back")
        focused = json.loads(hypr("activewindow", "-j")).get("title")
        do(dispatcher("SUPER + left"))
        other = json.loads(hypr("activewindow", "-j")).get("title")
        check(other != focused and other in ("one", "two"), f"focus moves to the neighbouring tile ({focused} -> {other})")
        before = client(other)["at"]
        do(dispatcher("SUPER + SHIFT + right"))
        check(client(other)["at"] != before, f"and the window moves within the layout ({before} -> {client(other)['at']})")


def main():
    which = (sys.argv[1:] or ["wayfire"])[0]
    (wayfire if which == "wayfire" else hyprland)()
    print(f"navigation ({which}): " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
