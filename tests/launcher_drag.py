#!/usr/bin/env python3
"""A file carried out of the launcher into a window (modules/launcher/Carry.qml), with a real pressed button in a private
Wayfire session: the window gets the file's address once and the launcher closes; beside the windows and after Esc nothing is
dropped and the launcher is back with its words; a plain click still opens the file. The pictures: tests/out/launcher-drag-*.png.

    python3 tests/launcher_drag.py [LOOK...]        palette, deck, looking-glass, two-pane, descent; all of them when none is named
"""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import session  # noqa: E402

try:
    import gi
    gi.require_version("Gtk", "3.0")
except (ImportError, ValueError):
    print("skip: no GTK 3 for Python, the window that takes the file is made with it")
    sys.exit(0)

SHOTS = ROOT / "tests/out"
SHOTS.mkdir(exist_ok=True)
FIRST = {"palette": (490, 193), "deck": (600, 197), "looking-glass": (470, 172), "two-pane": (200, 97), "descent": (640, 180)}      # the first row, at 1280 x 720
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)
    return ok


def until(what, seconds=5):
    end = time.time() + seconds
    while time.time() < end:
        if what():
            return True
        time.sleep(0.05)
    return False


def one(look):
    with tempfile.TemporaryDirectory(prefix="zoria-ldrag-") as work:
        home, opened, log = Path(work) / "home", Path(work) / "opened", Path(work) / "drops"
        for name in ("Documents/trips/hills & 50% ąę.pdf", "bin/launch-hills.sh"):
            (home / name).parent.mkdir(parents=True, exist_ok=True)
            (home / name).write_text("#!/bin/sh\ntouch \"$HOME/ran\"\n")
        address = f"file://{home}/Documents/trips/hills%20%26%2050%25%20%C4%85%C4%99.pdf"
        more = {**fixed_apps(work), "ZORIA_FIND_ROOT": str(home), "HOME": str(home), "ZORIA_TEST_OPENED": str(opened), "DROP_LOG": str(log)}
        with session("GHOST", extra={"config.crtEffects": False, "config.launcherStyle": look}, env_extra=more, plugins_extra=("stipc",)) as env:
            def ipc(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def rows():
                return json.loads(ipc("launcher", "rows") or "[]")

            def there():
                return json.loads(ipc("action", "launcherState") or "{}")["asked"]

            def call(method, data):
                return wl.wayfire_call(env, method, data)

            def button(mode):
                call("stipc/feed_button", {"mode": mode, "combo": "BTN_LEFT"})
                time.sleep(0.1)

            def go(x, y):
                call("stipc/move_cursor", {"x": x, "y": y})
                time.sleep(0.02)

            def drops():
                return log.read_text().splitlines() if log.exists() else []

            def typed(text):
                go(1270, 700)
                ipc("launcher", "toggle")
                time.sleep(0.8)
                subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-d", "30", text], env=env, check=True)
                time.sleep(0.7)
                return rows()

            def carry(to, tag=""):
                x, y = FIRST[look]
                go(x - 4, y)
                go(x, y)
                button("press")
                for i in range(1, 26):
                    go(x + (to[0] - x) * i / 25, y + (to[1] - y) * i / 25)
                time.sleep(0.4)
                if tag:
                    subprocess.run(["grim", str(SHOTS / f"launcher-drag-{look}-{tag}.png")], env=env, check=True)

            time.sleep(2)
            chat = subprocess.Popen([sys.executable, "-B", str(ROOT / "tests/drop_target.py")], env=env, stderr=subprocess.DEVNULL)

            def view():
                return next((v["geometry"] for v in call("window-rules/list-views", {}) if v.get("title") == "Chat" and v.get("mapped")), None)
            if not check(until(view, 10), f"{look}: the window that takes it is there"):
                return
            time.sleep(1)
            g = view()
            middle, beside = (g["x"] + g["width"] / 2, g["y"] + g["height"] / 2), (12, 600)

            got = typed("50%")
            check(got[0][0] == "file", f"{look}: the file is the first row: {got}")
            carry(middle, "window")
            check(there(), f"{look}: carried: the launcher has not been closed")
            button("release")
            check(until(lambda: drops() == [f"dropped {address} copy"]), f"{look}: the window gets the file's address, once, to copy: {drops()}")
            check(until(lambda: not there()), f"{look}: and the launcher closes")
            check(not opened.exists(), f"{look}: the file has not been opened by it")

            if look == "palette":
                got = typed("50%")
                carry(beside, "beside")
                button("release")
                time.sleep(0.6)
                subprocess.run(["grim", str(SHOTS / f"launcher-drag-{look}-back.png")], env=env, check=True)
                check(there() and rows() == got and len(drops()) == 1, "beside the windows: the launcher is back with the same rows, nothing is dropped")
                carry(middle)
                call("stipc/feed_key", {"key": "KEY_ESC", "state": True})
                call("stipc/feed_key", {"key": "KEY_ESC", "state": False})
                time.sleep(0.5)
                subprocess.run(["grim", str(SHOTS / f"launcher-drag-{look}-esc.png")], env=env, check=True)
                button("release")
                time.sleep(0.6)
                check(there() and rows() == got and len(drops()) == 1, "Esc: it is back at once, and letting go drops nothing")
                carry(middle)
                button("release")
                check(until(lambda: len(drops()) == 2) and until(lambda: not there()), "and it can be carried again")
                typed("50%")
                go(*FIRST[look])
                button("press")
                go(FIRST[look][0] + 3, FIRST[look][1])
                button("release")
                check(until(lambda: opened.exists() and "ąę.pdf" in opened.read_text()) and until(lambda: not there()), "a click, even with a trembling hand, still opens it")
                got = typed("launch-hi")
                carry(middle)
                button("release")
                check(until(lambda: len(drops()) == 3) and drops()[-1].endswith("/bin/launch-hills.sh copy") and not (home / "ran").exists(), f"a script may be carried, and does not run: {got}")
                check(until(lambda: not there()), "and the launcher closes")
                got = typed("trips")
                carry(middle)
                button("release")
                check(until(lambda: len(drops()) == 4) and drops()[-1] == f"dropped file://{home}/Documents/trips copy", f"a folder too: {drops()[-1]}")
                left = subprocess.run(["pgrep", "-f", "zoria-helper carr[y]"], capture_output=True, text=True).stdout.split()
                check(not [p for p in left if f"XDG_RUNTIME_DIR={env['XDG_RUNTIME_DIR']}".encode() in Path(f"/proc/{p}/environ").read_bytes()], "nothing goes on asking where the pointer is")
            chat.terminate()
            text = (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
            bad = [x for x in text.splitlines() if any(n in x for n in ("Carry", "auncher", "CommandCenter")) and ("WARN" in x or "ERROR" in x)]
            check(not bad, f"{look}: nothing in the log about it" + ("" if not bad else ": " + bad[0]))


for name in sys.argv[1:] or FIRST:
    one(name)
print("launcher, a file carried out: " + ("all good" if not fails else f"{len(fails)} failed"))
sys.exit(bool(fails))
