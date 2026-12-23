#!/usr/bin/env python3
"""What a screenshot is of, pointed at on the desktop (modules/shot, services/ShotPick.qml), in a private headless Wayfire
with stipc's pointer and keys: an area dragged, a window clicked, a screen; Esc and a right click take nothing; one
picker at a time; the picker itself is never in the picture; and your own region key asks the same way.

    python3 tests/shot_picker.py [PRESET]
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

PRESET = sys.argv[1] if len(sys.argv) > 1 else "STANDARD"
HELPER = str(ROOT / "bin/zoria-helper")


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    shots = ROOT / ".work/shots"
    shots.mkdir(parents=True, exist_ok=True)
    with session(PRESET, extra={"config.crtEffects": False}, plugins_extra=("stipc",)) as env:
        work = Path(env["ZORIA_WORK"])

        def wf(method, data=None):
            return json.loads(subprocess.run([HELPER, "wf", method, json.dumps(data or {})], env=env, capture_output=True, text=True).stdout or "{}")

        def state():
            out = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "screenshot", "pickState"], env=env, capture_output=True, text=True).stdout
            return json.loads(out or "{}")

        def until(test, secs=8):
            t0 = time.time()
            while time.time() - t0 < secs:
                if test():
                    return True
                time.sleep(0.1)
            return False

        def move(x, y):
            wf("stipc/move_cursor", {"x": x, "y": y})
            time.sleep(0.12)

        def button(name, mode="full"):
            wf("stipc/feed_button", {"combo": name, "mode": mode})
            time.sleep(0.12)

        def key(name):
            for down in (True, False):
                wf("stipc/feed_key", {"key": name, "state": down})
            time.sleep(0.2)

        def ask(name, *args):
            """The helper asked for a picture into NAME; waits for the picker."""
            f = work / f"{name}.png"
            p = subprocess.Popen([HELPER, "labwc", "screenshot-for", str(f), "pick", *args], env=env)
            until(lambda: state().get("active"))
            time.sleep(0.6)
            return p, f

        def size(f):
            head = f.read_bytes()[:24] if f.exists() else b""
            return (int.from_bytes(head[16:20], "big"), int.from_bytes(head[20:24], "big")) if head[:4] == b"\x89PNG" else None

        def colours(f):
            """The picture's colours, most common first."""
            r = subprocess.run(["magick", str(f), "-format", "%c", "histogram:info:-"], capture_output=True, text=True).stdout
            return sorted(((int(ln.split(":")[0]), ln.split("#")[1][:6]) for ln in r.splitlines() if "#" in ln), reverse=True)

        foot = subprocess.Popen(["foot", "-c", "/dev/null", "-a", "zt-green", "-o", "colors-dark.background=18a030", "-o", "cursor.blink=no", "sh", "-c", "printf '\\033[?25l'; sleep 300"], env=env,
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            def view():
                v = wf("window-rules/list-views")
                v = v if isinstance(v, list) else v.get("views", [])
                return next((w for w in v if w.get("app-id") == "zt-green" and w.get("mapped")), None)
            until(view)
            time.sleep(1)
            g = view()["geometry"]
            mid = (g["x"] + g["width"] // 2, g["y"] + g["height"] // 2)

            p, f = ask("area", "Firefox")
            check(state().get("active") and state().get("who") == "Firefox" and state().get("mode") == "area", f"the picker opens and says who asks ({state()})")
            move(*mid)
            subprocess.run(["grim", str(shots / "shot-picker-open.png")], env=env)
            a, b = (mid[0] - 60, mid[1] - 40), (mid[0] + 60, mid[1] + 40)
            move(*a)
            button("BTN_LEFT", "press")
            move(*mid)
            move(*b)
            subprocess.run(["grim", str(shots / "shot-picker-area.png")], env=env)
            check(p.poll() is None and not f.exists(), "nothing is taken while the button is down")
            button("BTN_LEFT", "release")
            check(p.wait(10) == 0 and size(f) == (120, 80), f"an area dragged is that area ({size(f)}, 120 by 80 wanted)")
            check(colours(f)[:1] == [(9600, "18A030")], f"with nothing of the picker in it ({colours(f)[:3]})")

            p, f = ask("window")
            key("KEY_W")
            move(*mid)
            check(state().get("mode") == "window" and state().get("windows", 0) >= 1, f"W: windows ({state()})")
            subprocess.run(["grim", str(shots / "shot-picker-window.png")], env=env)
            button("BTN_LEFT")
            check(p.wait(10) == 0 and size(f) == (g["width"], g["height"]), f"a window clicked is that window ({size(f)}, {g['width']} by {g['height']})")

            whole = tuple(json.loads(subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "inspect"], env=env, capture_output=True, text=True).stdout).get("screen", []))
            p, f = ask("screen")
            key("KEY_S")
            key("KEY_ENTER")
            check(p.wait(10) == 0 and size(f) == whole, f"S and Enter: the whole screen ({size(f)}, {whole})")

            p, f = ask("esc")
            key("KEY_ESC")
            check(p.wait(10) == 1 and not f.exists(), "Esc takes nothing, and says so")
            p, f = ask("right")
            move(mid[0] + 5, mid[1])
            button("BTN_RIGHT")
            check(p.wait(10) == 1 and not f.exists(), "a right click takes nothing either")
            p, f = ask("still")
            button("BTN_RIGHT")
            asked = time.time()
            until(lambda: p.poll() is not None)                 # a busy computer needs more than a second for it
            check(p.poll() == 1, f"and with a pointer that has not moved since the picker opened ({time.time() - asked:.1f} s, {state()})")
            if p.poll() is None:
                key("KEY_ESC")
                p.wait(10)
            p, f = ask("click")
            move(*mid)
            button("BTN_LEFT")
            time.sleep(0.4)
            check(p.poll() is None and state().get("active"), "a click without a drag is no area: it still waits")
            second = subprocess.run([HELPER, "labwc", "screenshot-for", str(work / "second.png"), "pick"], env=env, timeout=10).returncode
            check(second == 1 and p.poll() is None, "a second one asked meanwhile is refused, the first goes on")
            p.terminate()
            check(p.wait(10) == 1 and until(lambda: not state().get("active")), "the one who asked goes away: so does the picker")

            r = subprocess.Popen([HELPER, "labwc", "screenshot", "region", str(work / "own")], env=env)
            until(lambda: state().get("active"))
            time.sleep(0.5)
            check(state().get("who") == "", "your own region key asks the same way, for nobody")
            move(*a)
            button("BTN_LEFT", "press")
            move(*b)
            button("BTN_LEFT", "release")
            r.wait(15)
            made = list((work / "own").glob("*.png")) if (work / "own").exists() else []
            check(len(made) == 1 and size(made[0]) == (120, 80), f"and saves the file as before ({[size(m) for m in made]})")
            check(not list(Path(env["XDG_RUNTIME_DIR"]).glob("zoria-shot-*")), "no answer is left lying about")
        finally:
            foot.terminate()
    print("\n" + (f"{len(fails)} failed" if fails else "all good"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
