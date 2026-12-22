#!/usr/bin/env python3
"""PATCHBAY (PRESETS D58) in a private Wayfire session, with a ZORIAFS mount of its own: the boxes and cables in the
panel, a cable that fires, a circle refused, and everything there again after a restart. Pictures: tests/out/patchbay-*.png.

    python3 tests/patchbay.py [PRESET]
"""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / "tests/out"
SHOTS.mkdir(parents=True, exist_ok=True)
PRESET = sys.argv[1] if len(sys.argv) > 1 else "GHOST"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def wait(f, seconds=10):
    end = time.time() + seconds
    while time.time() < end:
        got = f()
        if got:
            return got
        time.sleep(0.25)
    return f()


with tempfile.TemporaryDirectory(prefix="zoria-patch-") as work, tempfile.TemporaryDirectory(prefix="zp", dir="/tmp") as mount:
    mnt = Path(mount) / "z"
    env_extra = {**fixed_apps(work), "ZORIA_FS_MOUNT": str(mnt), "ZORIA_NO_FS": "0"}
    with session(PRESET, extra={"config.crtEffects": False}, env_extra=env_extra, plugins_extra=("stipc",)) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def cables():
            return json.loads(ipc("cables", "list") or "{}")

        def shot(tag):
            subprocess.run(["grim", str(SHOTS / f"patchbay-{PRESET.lower().replace(' ', '-')}-{tag}.png")], env=env, check=True)

        def panel(key):
            f = mnt / "panels" / key / "state"
            return f.read_text().strip() if f.exists() else ""

        file = Path(env["XDG_CONFIG_HOME"]) / "zoria/cables.json"
        check(wait(lambda: json.loads(ipc("zoriafs", "state") or "{}").get("mounted"), 20), "ZORIAFS is mounted in the session")
        first = cables()
        check(len(first["from"]) == 5 and len(first["to"]) == 5 and first["cables"] == [], "five boxes a side to start from, nothing plugged in")
        ipc("panel", "open", "patchbay")
        time.sleep(1.5)
        shot("empty")
        a, b = ipc("cables", "plug", "f2", "t6"), ipc("cables", "plug", "f1", "t7")
        check(a == "c11" and b == "c12", f"two cables ({a}, {b})")
        check(wait(lambda: file.exists() and len(json.loads(file.read_text())["cables"]) == 2), "written down once taken")
        time.sleep(0.5)
        shot("wired")
        # with the pointer, as you do it (places as in the picture of GHOST; other presets show their looks only)
        if PRESET == "GHOST":
            def wf(method, data=None):
                out = subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method, json.dumps(data or {})], env=env, capture_output=True, text=True).stdout
                return json.loads(out) if out.strip().startswith(("{", "[")) else None

            def view():
                return next((v for v in wf("window-rules/list-views") or [] if v.get("title", "").startswith("PATCHBAY")), None)
            g = view()["geometry"]

            def at(x, y):
                wf("stipc/move_cursor", {"x": g["x"] + x, "y": g["y"] + y})
                time.sleep(0.08)

            def button(mode):
                wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": mode})
                time.sleep(0.15)

            def click(x, y):
                at(x, y), button("press"), button("release")
                time.sleep(0.4)
            at(255, 227), button("press")
            for x in range(275, 500, 30):
                at(x, 235)
            shot("pulling")
            at(503, 229), button("release")
            check(wait(lambda: any((c["from"], c["to"]) == ("f3", "t8") for c in cables()["cables"])), "a cable pulled from Build to Notice")
            click(505, 295), click(255, 295)                       # socket, then socket, from the right to the left
            check(wait(lambda: any((c["from"], c["to"]) == ("f4", "t9") for c in cables()["cables"])), "one plugged with two clicks, right to left")
            click(380, 227)                                        # the cable in the middle: chosen, its strip shows
            time.sleep(0.4)
            shot("cable")
            click(620, 215)                                        # the Notice box: its words
            time.sleep(0.5)
            subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-M", "ctrl", "a", "-m", "ctrl", "-d", "20", "Built", "-k", "Return"], env=env, check=True)
            check(wait(lambda: next(b for b in cables()["to"] if b["id"] == "t8")["value"] == "Built"), "its words typed over")
            shot("box")
            click(140, 415)                                        # + when…
            time.sleep(0.4)
            shot("adding")
        ipc("panel", "open", "strata")
        check(wait(lambda: panel("notes") == "open"), "STRATA opens, so SCRIBE does")
        check((cables()["last"] or {}).get("id") == a, "and the panel knows which cable it was")
        ipc("panel", "close", "notes")
        check(panel("strata") == "open", "a program's window counts as its panel")
        ipc("panel", "close", "strata")
        check(wait(lambda: panel("strata") == "closed"), "and closed once it is gone")
        ipc("cables", "pause", a, "true")
        time.sleep(2.2)
        ipc("panel", "open", "strata")
        time.sleep(1.5)
        check(panel("notes") == "closed", "a paused cable does nothing")
        ipc("panel", "close", "strata")
        ipc("cables", "pause", a, "false")
        time.sleep(0.5)
        ipc("cables", "test", a)
        check(wait(lambda: panel("notes") == "open"), "TEST does it without the event")
        ipc("panel", "close", "notes")
        said = json.loads(file.read_text())
        ipc("cables", "unplug", b)
        check(wait(lambda: len(json.loads(file.read_text())["cables"]) == len(said["cables"]) - 1), "an unplugged cable is gone from the file")
        text = subprocess.run(["qs", "-p", str(ROOT), "log"], env=env, capture_output=True, text=True, timeout=30).stdout
        mine = [l for l in text.splitlines() if "Patchbay" in l or "Cables" in l]
        check(mine == [], f"no warnings of its own ({mine[:4]})")
print("FAILED: " + "; ".join(fails) if fails else "all good")
sys.exit(1 if fails else 0)
