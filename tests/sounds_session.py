#!/usr/bin/env python3
"""The interface sounds (services/Sounds.qml) in a private labwc session (tests/lsession.py), with real key injection
(wtype). A test session never reaches a sound card: the bank is compiled but never made, and what would have played is in
the log read over IPC ("sounds"). Typing in the launcher clacks key by key; a panel opening and closing, a notification, a
screenshot's notice, a critical warning, another workspace and a toggle in the menu each have theirs; the switches turn
them off.

    python3 tests/sounds_session.py
"""
import json
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import session  # noqa: E402
from shots import ROOT  # noqa: E402


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what)
        if not ok:
            fails.append(what)

    with session("standard") as env:
        def call(target, *a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", target, *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def state():
            return json.loads(call("sounds", "list") or "{}")

        def heard(wait=1.2):
            time.sleep(wait)
            log = state().get("log", [])
            call("sounds", "clear")
            return log

        def keys(*names):
            for n in names:
                subprocess.run(["wtype", "-k", n], env=env)
                time.sleep(0.25)

        def typed(text):
            subprocess.run(["wtype", "-d", "90", text], env=env)
            time.sleep(0.3)

        time.sleep(4)
        call("launcher", "toggle")                                  # before anything asked for the sounds: the first open sounds too
        time.sleep(1.2)
        call("launcher", "toggle")
        time.sleep(0.8)
        s = state()
        check(s.get("log", [])[:2] == ["open", "close"], f"the sounds listen from the start ({s.get('log')})")
        call("sounds", "clear")
        check(s.get("enabled") is True and s.get("bank") == "test",
              f"QtMultimedia is there and the bank compiles, but a test session never makes it ({s.get('bank')}: {s.get('error', '')[:120]})")
        subprocess.run(["wtype", "-k", "End"], env=env)            # a new virtual keyboard's first key can be lost
        heard(0.5)

        # the launcher: open, a line typed, one character taken back and typed again, Enter
        call("launcher", "toggle")
        check(heard() == ["open"], "the launcher opens with a sound")
        typed(">echo hi")
        keys("BackSpace")
        typed("i")
        keys("Return")
        log = heard(1.5)
        plain = [re.sub(r"^key\d$", "key", n) for n in log]
        want = ["key"] * 5 + ["space"] + ["key"] * 2 + ["back", "key", "enter"]
        check(plain[:len(want)] == want, f"each key clacks, Space and Backspace their own, Enter last ({log})")
        variants = [n for n in log if n.startswith("key")]
        check(all(a != b for a, b in zip(variants, variants[1:])), "never the same key twice running")
        keys("Escape", "Escape")
        time.sleep(0.8)
        if json.loads(call("action", "inspect")).get("launcherOpen"):
            call("launcher", "toggle")
        check("close" in heard(), "and closes with one")

        # notifications; a screenshot's notice is the shutter, a failed one is silent
        subprocess.run(["notify-send", "Hello", "a notification"], env=env, timeout=10)
        check(heard() == ["notify"], "a notification")
        subprocess.run(["notify-send", "-a", "Screenshot", "Screenshot saved", "/tmp/x.png"], env=env, timeout=10)
        check(heard() == ["shutter"], "a screenshot taken")
        subprocess.run(["notify-send", "-a", "Screenshot", "Screenshot failed", "no"], env=env, timeout=10)
        check(heard() == [], "a failed one makes no sound")

        # a critical warning
        call("alerts", "inject", "test-sound", "TEST", "A warning", "for the sound")
        check(heard() == ["alert"], "a critical warning")
        call("alerts", "clear")
        heard(0.5)

        # another workspace
        subprocess.run([str(ROOT / "bin/revish-workspaces"), "switch", "2"], env=env, timeout=10)
        log = heard(1.5)
        check(log == ["workspace"], f"another workspace ({log}, now {json.loads(call('action', 'inspect')).get('workspace')})")
        subprocess.run([str(ROOT / "bin/revish-workspaces"), "switch", "1"], env=env, timeout=10)
        heard(1.5)

        # a toggle flipped in the menu for everything (Do not disturb, on and back off)
        call("action", "run", "ui:menu")
        time.sleep(1.2)
        typed("toggles")
        keys("Return")
        typed("disturb")
        keys("Return")
        time.sleep(0.5)
        keys("Return")
        log = heard()
        flips = [n for n in log if n.startswith("toggle")]
        check(flips == ["toggle-on", "toggle-off"], f"a toggle clicks on and off ({log})")
        check(log[:1] == ["open"] and any(n.startswith("key") for n in log), f"the menu opens with a sound, and its field clacks too")
        keys("Escape", "Escape", "Escape")
        heard(0.8)

        # the switches: typing off leaves the panels; everything off leaves nothing
        call("action", "setting", "config.soundTyping", "false")
        call("launcher", "toggle")
        time.sleep(0.8)
        typed("ab")
        log = heard()
        check(log == ["open"], f"typing switched off: the launcher still opens with a sound, the keys are quiet ({log})")
        call("launcher", "toggle")
        heard(0.8)
        call("action", "setting", "config.sounds", "false")
        call("launcher", "toggle")
        time.sleep(0.8)
        call("launcher", "toggle")
        check(heard() == [] and call("sounds", "play", "notify") == "false", "all sounds off: nothing at all")
    print("sounds: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
