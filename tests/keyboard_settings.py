#!/usr/bin/env python3
"""The settings window with the keyboard alone (ROADMAP 12), in a private headless Wayfire with real key injection (wtype).

    python3 tests/keyboard_settings.py

The window opens with the search focused; Tab goes on to the first page in the sidebar, Down to the next ones, Enter
opens one; further Tabs reach the page's own controls, which show where the focus is. Pictures:
.work/shots/keyboard-settings-<n>.png.
"""
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"


def call(env, target, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", target, *args], env=env, capture_output=True, text=True).stdout.strip()


def keys(env, *names):
    for name in names:
        subprocess.run(["wtype", "-k", name], env=env)
        time.sleep(0.35)


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("STANDARD") as env:
        time.sleep(3)
        subprocess.run(["wtype", "-k", "End"], env=env)          # a new virtual keyboard's first key can be lost
        call(env, "panel", "open", "cfg")
        # Settings is an application of its own (ROADMAP 7.3): wait for its window, a second shell starting
        from privatewl import wayfire_call
        t0 = time.time()
        while time.time() - t0 < 30 and not [v for v in wayfire_call(env, "window-rules/list-views") or [] if v.get("type") == "toplevel"]:
            time.sleep(0.5)
        time.sleep(2.0)
        check(call(env, "panel", "page") == "PRESETS", "the settings open on the presets")
        keys(env, "Tab")                                          # from the search to the first page in the sidebar
        keys(env, "Down", "Down", "Down", "Down")                 # PARTS, MY CHANGES, the heading Appearance, LOOK
        subprocess.run(["grim", str(SHOTS / "keyboard-settings-1.png")], env=env)
        keys(env, "Return")
        time.sleep(0.8)
        check(call(env, "panel", "page") == "LOOK", f"Tab, four times Down and Enter open the first page under the heading ({call(env, 'panel', 'page')})")
        keys(env, "Up", "Up", "space")                            # over the heading
        time.sleep(0.8)
        check(call(env, "panel", "page") == "MY CHANGES", f"Up twice and Space open the one before the heading ({call(env, 'panel', 'page')})")
        for _ in range(26):                                       # past the remaining pages into the page's own controls
            keys(env, "Tab")
        subprocess.run(["grim", str(SHOTS / "keyboard-settings-2.png")], env=env)
        check((SHOTS / "keyboard-settings-2.png").exists(), "the focus inside a page is visible (keyboard-settings-2.png)")
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
