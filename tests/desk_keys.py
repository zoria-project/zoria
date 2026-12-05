#!/usr/bin/env python3
"""Super+W, Super+G and Super+D in a private Wayfire session (ROADMAP 23; assets/keys.json): the keys are pressed for
real through Wayfire's stipc plugin, nothing reaches your desktop.

  tests/desk_keys.py

Super+W puts the windows side by side (scale) and Super+G shows the desktops as a grid (expo): the screen changes and
the same key brings it back. Super+D minimises every window and, pressed again, brings them all back. Meta alone
opens the launcher, and the mouse's speed, acceleration and scrolling from the INPUT page reach Wayfire's file.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from shots import ROOT  # noqa: E402

FAIL = []
SHOTS = ROOT / ".work/shots"


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        FAIL.append(what)


def main():
    from wsession import session
    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("standard", plugins_extra=("stipc",)) as env:
        def wf(method, data=None):
            r = subprocess.run([str(ROOT / "bin/revish-helper"), "wf", method] + ([json.dumps(data)] if data is not None else []),
                               env=env, capture_output=True, text=True)
            return json.loads(r.stdout or "null")

        def chord(key):
            wf("stipc/feed_key", {"key": "KEY_LEFTMETA", "state": True})
            wf("stipc/feed_key", {"key": key, "state": True})
            wf("stipc/feed_key", {"key": key, "state": False})
            wf("stipc/feed_key", {"key": "KEY_LEFTMETA", "state": False})

        def shot(name):
            p = SHOTS / f"deskkeys-{name}.png"
            subprocess.run(["grim", str(p)], env=env, check=True)
            return p.read_bytes()

        def tops():
            return [v for v in wf("window-rules/list-views") or [] if v.get("type") == "toplevel" and v.get("app-id") == "foot"]

        for t in ("one", "two"):
            subprocess.Popen(["foot", "-T", t], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        t0 = time.time()
        while len(tops()) < 2 and time.time() - t0 < 15:
            time.sleep(0.3)
        check(len(tops()) == 2, "two windows are up")
        time.sleep(1.5)
        plain = shot("plain")

        for key, name, what in (("KEY_W", "windows", "Super+W: the windows side by side (scale)"),
                                ("KEY_G", "grid", "Super+G: the desktops as a grid (expo)")):
            chord(key)
            time.sleep(1.5)
            check(shot(name) != plain, what)
            chord(key)
            time.sleep(1.5)
            check(len(tops()) == 2 and not any(v.get("minimized") for v in tops()), "… and the same key puts it away")

        chord("KEY_D")
        t0 = time.time()
        while not all(v.get("minimized") for v in tops()) and time.time() - t0 < 6:
            time.sleep(0.3)
        check(all(v.get("minimized") for v in tops()), "Super+D: every window is minimised")
        time.sleep(0.8)
        shot("desktop")
        chord("KEY_D")
        t0 = time.time()
        while any(v.get("minimized") for v in tops()) and time.time() - t0 < 6:
            time.sleep(0.3)
        check(not any(v.get("minimized") for v in tops()), "Super+D again: they are all back")
        # Meta pressed and let go on its own: the launcher (INPUT → "Meta alone opens", the shell unless switched off)
        time.sleep(1.0)
        before = shot("before-meta")
        wf("stipc/feed_key", {"key": "KEY_LEFTMETA", "state": True})
        wf("stipc/feed_key", {"key": "KEY_LEFTMETA", "state": False})
        time.sleep(1.5)
        check(shot("meta") != before, "Meta alone opens the launcher")
        wf("stipc/feed_key", {"key": "KEY_ESC", "state": True})
        wf("stipc/feed_key", {"key": "KEY_ESC", "state": False})

        # the mouse: what the INPUT page sets reaches Wayfire's own file
        helper = [str(ROOT / "bin/revish-helper"), "input", "set"]
        for k, v in (("pointerSpeed", "-20"), ("scrollSpeed", "150"), ("naturalScroll", "on"), ("mouseAccel", "adaptive")):
            subprocess.run(helper + [k, v], env=env, capture_output=True, text=True, timeout=30)
        ini = "".join(p.read_text() for p in Path(env["XDG_CONFIG_HOME"]).glob("revish/wayfire.ini")) + \
            "".join(p.read_text() for p in Path(env["REVISH_WORK"]).parent.glob("wayfire.ini")) + \
            "".join(p.read_text() for p in Path(env["REVISH_WORK"]).glob("wayfire.ini"))
        for line in ("mouse_cursor_speed = -0.2", "mouse_scroll_speed = 1.5", "mouse_natural_scroll = true", "mouse_accel_profile = adaptive"):
            check(line in ini, "INPUT → Wayfire: " + line)
    print("desk keys: all good" if not FAIL else f"desk keys: {len(FAIL)} failed")
    return 1 if FAIL else 0


if __name__ == "__main__":
    sys.exit(main())
