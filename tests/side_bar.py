#!/usr/bin/env python3
"""The bar down a side of the screen, narrow (pictures) and wide (names), in a private Wayfire session: everything on it stands
inside it and over nothing else, the inner edge pulls it wide and narrow, blocks are dragged and stepped in reading order,
the window list raises a window, and a bar laid down again is the one it was.

    python3 tests/side_bar.py [PRESET] [--shots DIR]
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
            return subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method, json.dumps(data)], env=env, capture_output=True, text=True, timeout=20).stdout

        def shot(name):
            if SHOTS:
                time.sleep(0.3)
                subprocess.run(["grim", str(SHOTS / f"side-{PRESET}-{name}.png")], env=env)

        def config(key):
            return json.loads(ipc(env, "get", "config." + key) or "null")

        def bar():
            return json.loads(call("blocks", "bar") or "null")

        def places(s):
            return [(b["name"], round(b["x"]), round(b["y"]), round(b["w"]), round(b["h"])) for b in s["blocks"] if b["name"] not in ("net", "cpu", "mem", "gpu", "temp", "clock")]

        def names():
            return [b["name"] for b in bar()["blocks"]]

        def middle(r):
            return r["x"] + r["w"] / 2, r["y"] + r["h"] / 2

        def part(name):
            r = json.loads(call("part", name) or "null")
            return middle(r) if r else None

        def to(x, y):
            wf("stipc/move_cursor", {"x": x, "y": y})
            time.sleep(0.1)

        def button(mode):
            wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": mode})
            time.sleep(0.12)

        def carry(a, b):
            to(*a)
            button("press")
            for i in range(1, 6):
                to(a[0] + (b[0] - a[0]) * i / 5, a[1] + (b[1] - a[1]) * i / 5)
            time.sleep(0.4)
            button("release")
            time.sleep(0.7)

        def key(name):
            for state in (True, False):
                wf("stipc/feed_key", {"key": name, "state": state})
            time.sleep(0.5)

        # nothing over the edge, nothing over another
        def tidy(what):
            s = bar()
            a, bs = s["area"], [b for b in s["blocks"] if b["w"] > 0 and b["h"] > 0]
            out = [b["name"] for b in bs if b["x"] < a["x"] - 1 or b["y"] < a["y"] - 1 or b["x"] + b["w"] > a["x"] + a["w"] + 1 or b["y"] + b["h"] > a["y"] + a["h"] + 1]
            over = [(p["name"], q["name"]) for i, p in enumerate(bs) for q in bs[i + 1:]
                    if min(p["x"] + p["w"], q["x"] + q["w"]) - max(p["x"], q["x"]) > 1.5 and min(p["y"] + p["h"], q["y"] + q["h"]) - max(p["y"], q["y"]) > 1.5]
            check(not out and not over, f"{what}: all of it inside, nothing over anything {out} {over}")
            return s

        wins = [subprocess.Popen(["alacritty", "--class", c, "-T", t, "-e", "sleep", "200"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                for c, t in (("one", "first window"), ("two", "second window"))]
        time.sleep(2.5)
        flat = bar()
        call("set", "barPosition", '"left"')
        time.sleep(1)
        s = tidy("on the left, narrow")
        check(s["area"]["w"] < 90 and s["area"]["h"] > 900 and s["area"]["x"] < 12, f"it stands on the left {s['area']}")
        shot("narrow")
        call("set", "barSideWidth", "216")
        time.sleep(1)
        s = tidy("on the left, wide")
        check(abs(s["area"]["w"] - 216) < 4, f"wide is as wide as it says {s['area']}")
        shot("wide")

        # the window list
        tasks = next((b for b in s["blocks"] if b["name"] == "tasks"), None)
        check(bool(tasks), "the windows are listed on it")

        def front():
            return [v["title"] for v in json.loads(wf("window-rules/list-views", {})) if v.get("activated") and v.get("title", "").endswith(" window")]
        if tasks:
            seen = set()
            # its own two windows are the last two rows; the ones above are pinned programs, and a click there starts them for real
            for y in (tasks["y"] + tasks["h"] - 51, tasks["y"] + tasks["h"] - 17):
                before = front()
                to(tasks["x"] + 90, y)
                button("full")
                time.sleep(0.6)
                now = front()
                if now and now != before:
                    seen.add(now[0])
            check(len(seen) >= 1, f"a click on a name brings that window to the front {sorted(seen)}")

        call("set", "barPosition", '"right"')
        time.sleep(1)
        s = tidy("on the right, wide")
        check(s["area"]["x"] + s["area"]["w"] > 1900, f"it stands on the right {s['area']}")

        # the grip on the inner edge
        call("edit")
        time.sleep(1.2)
        a = bar()["area"]
        mid = a["y"] + a["h"] / 2
        carry((a["x"] + 1, mid), (a["x"] + 156, mid))
        a = bar()["area"]
        check(a["w"] < 90 and config("barSideWidth") < 120, f"its inner edge pushed in makes it narrow {a} {config('barSideWidth')}")
        tidy("pushed narrow")
        carry((a["x"] + 1, mid), (a["x"] - 180, mid))
        a = bar()["area"]
        check(200 <= a["w"] <= 270 and config("barSideWidth") >= 180, f"and pulled out it is wide again {a} {config('barSideWidth')}")
        tidy("pulled wide")
        for name, narrow in (("narrow", True), ("wide", False)):
            p = part("strip " + name)
            check(bool(p), f"there is a small picture of the {name} one")
            if p:
                to(*p)
                button("full")
                time.sleep(0.8)
                check((bar()["area"]["w"] < 120) == narrow, f"and it makes it {name}")

        # blocks side by side are read as words are
        for width in ("0", "216"):
            call("set", "barSideWidth", width)
            time.sleep(0.8)
            was = names()
            by = {b["name"]: b for b in bar()["blocks"]}
            one = "vol"
            goal = by["launcher"]
            carry(middle(by[one]), (goal["x"] + goal["w"] / 2, goal["y"] + goal["h"] - 2))
            now = names()
            check(now.index(one) == now.index("launcher") + 1, f"the volume carried to the launcher stands after it ({width}) {now[:4]}")
            tidy("with a block moved")
            call("undo")
            time.sleep(0.6)
            check(names() == was, "Undo puts it back")
            by = {b["name"]: b for b in bar()["blocks"]}
            to(*middle(by[one]))
            button("full")
            time.sleep(0.4)
            key("KEY_DOWN")
            now = names()
            check(now.index(one) == was.index(one) + 1, f"the arrow down moves it one place on {was} {now}")
            call("undo")
            time.sleep(0.6)
        s = bar()
        by = {b["name"]: b for b in s["blocks"]}
        carry(middle(by["vol"]), (900, 500))
        check("vol" not in names(), "let go off the bar it is taken off")
        call("undo")
        call("done")
        time.sleep(0.5)

        # everything at once, and pieces
        call("set", "barIslands", "true")
        time.sleep(1)
        tidy("in pieces, wide")
        shot("pieces-wide")
        call("set", "barSideWidth", "0")
        time.sleep(1)
        tidy("in pieces, narrow")
        shot("pieces")
        call("undo")
        call("undo")
        call("set", "barSideWidth", "0")
        call("set", "barPosition", json.dumps("bottom" if flat["area"]["y"] > 500 else "top"))
        time.sleep(1.2)
        now = bar()
        check(now["area"] == flat["area"] and places(now) == places(flat), f"laid down again it is the one it was {now['area']} {flat['area']} {[p for p in places(now) if p not in places(flat)]}")
        for w in wins:
            w.terminate()

    log = (ROOT / ".work/shots/wsession.log").read_text(errors="replace")
    bad = [ln[:240] for ln in log.splitlines() if ("WARN" in ln or "ERROR" in ln) and any(w in ln for w in ("modules/bar", "desktop/Edit", "DesktopEditor", "Dock.qml", "Island"))]
    check(not bad, f"no warnings from it {bad[:6]}")
    print("PASS" if not fails else f"{len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
