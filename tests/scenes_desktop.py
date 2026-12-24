"""Living wallpapers in a whole private session: GHOST's own one stands on the desktop and moves, under every window and
with the mouse still the shell's; it rests with reduced motion; a picture put up by SCRIM takes its place and the scene
chosen again comes back; SCRIM ended by force is started again, and without it the still picture stands there.

    python3 tests/scenes_desktop.py
"""
import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def wait(f, seconds=12):
    end = time.time() + seconds
    while time.time() < end:
        if f():
            return True
        time.sleep(0.2)
    return False


def main():
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "scrim"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("GHOST", plugins_extra=("stipc",), ini_extra="[output:HEADLESS-1]\nmode = 1920x1080\n", env_extra={"ZORIA_SCENES": "1"}) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def wf(method, data=None):
            r = subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method] + ([json.dumps(data)] if data is not None else []), env=env, capture_output=True, text=True)
            return json.loads(r.stdout or "null")

        def living():
            return json.loads(ipc("wall", "living") or "{}")

        def look(name):                               # the bare desktop: the middle of the screen, no bar and no dock in it
            f = SHOTS / f"scenes-{name}.png"
            subprocess.run(["grim", "-g", "0,200 1920x600", str(f)], env=env, check=True, timeout=20)
            return f.read_bytes()

        def scrim(*a):
            return subprocess.run([str(ROOT / "bin/zoria-scrim"), *a], env={**env, "SCRIM_ROOT": str(ROOT)}, capture_output=True, text=True, timeout=20)

        def drawers():
            mine = []
            for q in Path("/proc").glob("[0-9]*"):
                try:
                    if b"--draw" in (q / "cmdline").read_bytes() and env["XDG_RUNTIME_DIR"].encode() in (q / "environ").read_bytes():
                        mine.append(int(q.name))
                except OSError:
                    pass
            return mine

        town = str(ROOT / "vendor/scrim/scenes/ghost-lowtown")
        check(wait(lambda: living().get("up") == town), f"GHOST's living wallpaper stands on the desktop ({living()})")
        check(ipc("wall", "now") == town, "and the shell says so")
        ipc("action", "setting", "config.reducedMotion", "false")
        # the test machine may be on battery, and then it rests as it should
        conf = Path(env["ZORIA_BASE_CONFIG_HOME"]) / "scrim/scrim.json"
        conf.parent.mkdir(parents=True, exist_ok=True)
        conf.write_text(json.dumps({"rest": {"battery": False}}))
        check(wait(lambda: living().get("rests") is False), "SCRIM's own settings say when it rests")
        time.sleep(1)
        a = look("moves")
        time.sleep(1.5)
        check(look("moves-b") != a, "it moves")
        # a click on the bare desktop brings the shell's own surface before SCRIM's: the scene is still seen through it, and
        # the pointer leaves nothing behind (it did, in 24: the surface was declared opaque)
        def pointer(x, y):
            wf("stipc/move_cursor", {"x": x, "y": y})
        window = subprocess.Popen(["alacritty", "-T", "over", "-e", "sleep", "60"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        wait(lambda: any(v.get("title") == "over" for v in wf("window-rules/list-views") or []))
        pointer(960, 420), wf("stipc/feed_button", {"mode": "full", "combo": "BTN_LEFT"})
        time.sleep(0.4)
        pointer(150, 640), wf("stipc/feed_button", {"mode": "full", "combo": "BTN_LEFT"})
        time.sleep(1)

        def strip():
            return subprocess.run(["grim", "-c", "-t", "ppm", "-g", "0,200 400x600", "-"], env=env, capture_output=True, timeout=20).stdout
        seen = [strip() for _ in range(4) if time.sleep(0.4) is None]
        check(len(set(seen)) > 1, "after a click on the bare desktop it still moves")
        window.terminate()
        ipc("action", "setting", "config.reducedMotion", "true")
        check(wait(lambda: living().get("rests") is True), "reduced motion: told to rest")
        time.sleep(1)
        pointer(150, 640)
        time.sleep(0.4)
        there = strip()
        for x in range(150, 390, 20):
            pointer(x, 500)
        pointer(1500, 640)
        time.sleep(0.4)
        gone = strip()
        pointer(150, 640)
        time.sleep(0.4)
        check(strip() == there and gone != there, "and the pointer leaves no trail")
        pointer(1500, 640)
        time.sleep(1)
        a = look("rests")
        time.sleep(1.5)
        check(look("rests-b") == a, "and it stands still")
        ipc("action", "setting", "config.reducedMotion", "false")

        # the mouse on the bare desktop is still the shell's: its menu opens on a right click
        before = look("menu-before")
        wf("stipc/move_cursor", {"x": 900, "y": 500})
        wf("stipc/feed_button", {"mode": "full", "combo": "BTN_RIGHT"})
        time.sleep(1)
        ipc("action", "setting", "config.reducedMotion", "true")
        views = [v.get("app-id", "") for v in wf("window-rules/list-views") or [] if v.get("mapped")]
        check("scrim-wallpaper" in views, f"it is a surface of the desktop's ({views})")
        check(look("menu") != before, "the desktop's menu opens over it")
        wf("stipc/feed_key", {"key": "KEY_ESC", "state": True}), wf("stipc/feed_key", {"key": "KEY_ESC", "state": False})
        ipc("action", "setting", "config.reducedMotion", "false")

        # SCRIM's window puts up a picture (its name has a comma), then a living one
        picture = Path(env["XDG_CACHE_HOME"]) / "hills, 100% green.png"
        picture.parent.mkdir(parents=True, exist_ok=True)
        picture.write_bytes((ROOT / "assets/wallpapers/lagoon-ridges-quiet.png").read_bytes())
        r = scrim("--put", str(picture))
        check(r.returncode == 0 and wait(lambda: ipc("wall", "now") == str(picture)), f"a picture put up by SCRIM ({r.stderr.strip()}, {ipc('wall', 'now')})")
        check(wait(lambda: not drawers()), "nothing is left drawing behind a picture")
        rows = str(ROOT / "vendor/scrim/scenes/redline-matrices")
        r = scrim("--put", rows)
        check(r.returncode == 0 and wait(lambda: living().get("up") == rows), f"a living one put up by SCRIM ({r.stderr.strip()}, {living()})")

        # it falls: again; three times: the still picture stands there and it is let be
        for n in range(3):
            pids = drawers()
            for p in pids:
                os.kill(p, signal.SIGKILL)
            if n < 2:
                check(bool(pids) and wait(lambda: living().get("up") == rows and drawers() and drawers() != pids), f"ended by force, it is there again ({n + 1})")
        time.sleep(4)
        check(living().get("fell") == 3 and not drawers(), f"after the third time it is let be ({living()})")
        a = look("still")
        time.sleep(1)
        check(look("still-b") == a and len(a) > 20000, "and its still picture stands there")

        # switched off in Settings: the still of the preset's own, no program
        ipc("action", "preset", "GHOST")
        ipc("action", "setting", "config.wallpaperDetails", "false")
        time.sleep(1.5)
        check(living().get("wanted") == "" and not drawers(), "wallpapers that move, switched off: none is drawn")
    print(f"{len(failures)} failed" if failures else "all good")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
