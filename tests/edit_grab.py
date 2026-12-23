#!/usr/bin/env python3
"""Edit Desktop with a real pointer, in a private Wayfire session: blocks of the bar carried along it, into its middle, onto a
panel, into the dock and off; the bar carried to another edge; its ends and its thickness pulled; Esc and Ctrl+Z.

    python3 tests/edit_grab.py [PRESET] [--shots DIR]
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
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def wf(method, data):
            subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method, json.dumps(data)], env=env, capture_output=True, text=True, timeout=20)

        def shot(name):
            if SHOTS:
                subprocess.run(["grim", str(SHOTS / f"grab-{PRESET}-{name}.png")], env=env)

        def config(key):
            return json.loads(ipc(env, "get", "config." + key) or "null")

        def stands(panel):
            return json.loads(call("desk", "blocks", panel) or "null")

        def block(panel, name):
            return next((b for b in stands(panel)["blocks"] if b["name"] == name), None)

        def names(panel):
            return [b["name"] for b in stands(panel)["blocks"]]

        def centre(r):
            return r["x"] + r["w"] / 2, r["y"] + r["h"] / 2

        def to(x, y):
            wf("stipc/move_cursor", {"x": x, "y": y})
            time.sleep(0.12)

        def button(mode):
            wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": mode})
            time.sleep(0.15)

        def key(combo):
            wf("stipc/feed_key", {"key": combo, "state": True})
            wf("stipc/feed_key", {"key": combo, "state": False})
            time.sleep(0.4)

        def carry(a, b, let_go=True, name=""):
            to(*a)
            button("press")
            for i in range(1, 6):
                to(a[0] + (b[0] - a[0]) * i / 5, a[1] + (b[1] - a[1]) * i / 5)
            to(*b)
            time.sleep(0.5)
            if name:
                shot(name)
            if let_go:
                button("release")
                time.sleep(0.5)

        def undone():
            return json.loads(call("desk", "state"))["undo"]

        time.sleep(2)
        first = names("bar")
        home, order = config("barPosition"), config("barOrder")
        off = next(b for b in ("nite", "clip", "shot", "bat", "vol") if b in first)          # a block to take off
        beside = "cpu" if "cpu" in first else "control"

        def level():
            a = stands("bar")["area"]
            return a["y"] + a["h"] / 2
        call("desk", "edit")
        time.sleep(1.2)
        shot("open")

        # along the bar: the clock beside the launcher
        launcher, clock = block("bar", "launcher"), block("bar", "clock")
        carry(centre(clock), (launcher["x"] + launcher["w"] + 4, centre(clock)[1]), name="along")
        got = names("bar")
        check(got.index("clock") == got.index("launcher") + 1 and "@clock" in config("barOrder"), f"the clock carried beside the launcher {got[:4]}")
        check(undone() == 1, "one drag is one step of Undo")
        call("desk", "undo")
        time.sleep(0.6)
        check(names("bar") == first and config("barOrder") == order, "and Undo puts it back")

        # into the middle; on a bar with the windows' names that room is theirs
        tasks = block("bar", "tasks")
        if not (tasks and tasks["x"] < 960 < tasks["x"] + tasks["w"]):
            carry(centre(block("bar", "clock")), (960, level()), name="middle")
            at = block("bar", "clock")
            check(config("barMiddle") == ["clock"] and at and at["middle"] and abs(centre(at)[0] - 960) < 4, f"the clock in the middle of the bar {at}")
            carry(centre(block("bar", "vol")), (1010, level()))
            check(config("barMiddle") == ["clock", "vol"], f"the volume after it {config('barMiddle')}")

        # off the bar
        carry(centre(block("bar", off)), (900, 600), name="off")
        check(off not in names("bar") and off not in config("barModules"), "a block let go off the bar is taken off")
        call("desk", "undo")
        time.sleep(0.6)
        check(off in names("bar"), "and Undo brings it back")

        # Esc while it is carried
        n, before = undone(), names("bar")
        carry(centre(block("bar", "net")), (900, 600), let_go=False)
        check("net" not in names("bar"), "carried off, the bar shows itself without it at once")
        key("KEY_ESC")
        button("release")
        time.sleep(0.5)
        check(names("bar") == before and undone() == n and json.loads(call("desk", "state"))["editing"], "Esc puts it back and the edit mode stays open")

        # into the dock and onto a panel of one's own, and back
        if stands("dock"):
            d = stands("dock")["area"]
            carry(centre(block("bar", "bat") or block("bar", "net")), (d["x"] + d["w"] - 6, d["y"] + d["h"] / 2), name="dock")
            check(len(config("dockBlocks")) == 1 and len(names("dock")) >= 1, f"a block of the bar's stands in the dock {config('dockBlocks')} {names('dock')}")
            carry(centre(block("bar", "shot") or block("bar", "clip")), (d["x"] + d["w"] - 6, d["y"] + d["h"] / 2), name="refused")
            check(len(config("dockBlocks")) == 1, "what only the bar can hold stays there")
        call("desk", "addPanel", "left")
        time.sleep(1.2)
        p = next(k for k in ("p1", "p2") if stands(k))
        count, a = len(names(p)), stands(p)["area"]
        carry(centre(block("bar", "net")), (a["x"] + a["w"] / 2, a["y"] + 40), name="panel")
        check(len(names(p)) == count + 1 and "net" in names(p)[:3] and "net" not in names("bar"), f"a block of the bar's on a panel of one's own {names(p)}")
        carry(centre(block(p, "net")), centre(block("bar", beside)))
        check(len(names(p)) == count and "net" in names("bar"), "and back onto the bar")
        b = names(p)
        carry(centre(block(p, b[0])), centre(block(p, b[3])))
        check(names(p) != b and sorted(names(p)) == sorted(b), f"the panel's own blocks in another order {names(p)}")

        # its ends
        area = stands("bar")["area"]
        centred = area["x"] + area["w"] / 2
        y = area["y"] + area["h"] / 2
        carry((area["x"] + 1, y), (area["x"] + 200, y), name="end")
        now = stands("bar")["area"]
        check(abs(now["x"] - area["x"] - 200) < 8 and config("barSpan")[0] > 5, f"the bar's end pulled in {now} {config('barSpan')}")
        carry((now["x"] + now["w"] - 1, y), (now["x"] + now["w"] - 195, y))
        now = stands("bar")["area"]
        check(abs((now["x"] + now["w"] / 2) - centred) < 3, f"the other end stops level with the first {now}")
        carry((now["x"] + 1, y), (1900, y))
        s = stands("bar")
        spans = sorted((b["x"], b["x"] + b["w"]) for b in s["blocks"])
        check(all(q[0] >= p[1] - 1 for p, q in zip(spans, spans[1:])), "and nothing on it covers anything")
        check(all(b["x"] >= s["area"]["x"] - 1 and b["x"] + b["w"] <= s["area"]["x"] + s["area"]["w"] + 1 for b in s["blocks"]), f"never shorter than what it holds {s['area']}")
        # its thickness
        area = s["area"]
        inner, away = (area["y"] + area["h"] - 1, 18) if home == "top" else (area["y"] + 1, -18)
        carry((area["x"] + area["w"] / 2, inner), (area["x"] + area["w"] / 2, inner + away), name="thick")
        check(abs(stands("bar")["area"]["h"] - area["h"] - 18) <= 2, f"the bar made thicker {stands('bar')['area']}")

        # to another edge, taken hold of where no block is
        for _ in range(4):
            call("desk", "undo")
        time.sleep(0.8)
        s = stands("bar")
        y = s["area"]["y"] + s["area"]["h"] / 2
        inside = next((x, y) for x in range(int(s["area"]["x"]) + 300, 1900, 4) if all(not (b["x"] - 5 < x < b["x"] + b["w"] + 5) for b in s["blocks"] if b["name"] != "tasks"))
        across = "bottom" if home == "top" else "top"
        carry(inside, (300, 1000 if across == "bottom" else 80), name="edge")
        check(config("barPosition") == across and (stands("bar")["area"]["y"] > 900) == (across == "bottom"), f"the bar carried to the {across} edge {stands('bar')['area']}")
        carry((inside[0], level()), (60, 500), let_go=False, name="side")
        check(config("barPosition") == "left", "over the left edge it stands there at once")
        to(960, 500)
        time.sleep(0.6)
        check(config("barPosition") == across, "and over no edge it is back where it was")
        button("release")
        time.sleep(0.5)
        n = undone()
        for _ in range(n):
            call("desk", "undo")
        time.sleep(1)
        check(names("bar") == first and config("barSpan") == [0, 100] and config("barPosition") == home and config("dockBlocks") == [] and config("barMiddle") == [],
              f"Undo walks all of it back ({n} steps) {[x for x in names('bar') if x not in first]} {[x for x in first if x not in names('bar')]} "
              f"{config('barSpan')} {config('barPosition')} {config('dockBlocks')} {config('barMiddle')}")
        call("desk", "done")

    log = (ROOT / ".work/shots/wsession.log").read_text(errors="replace")
    bad = [ln[:240] for ln in log.splitlines() if ("WARN" in ln or "ERROR" in ln)
           and any(w in ln for w in ("EditGrab", "EditDashes", "DesktopEditor", "DeskWidgets", "Bar.qml", "barLayout", "UserPanel", "PanelBlock", "PanelPopups", "Dock.qml", "Island"))]
    check(not bad, f"no warnings from it {bad[:6]}")
    print("PASS" if not fails else f"{len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
