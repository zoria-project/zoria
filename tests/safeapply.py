#!/usr/bin/env python3
"""Going back to the state before a preset restores it exactly (the REVERT button), in a private session.

    python3 tests/safeapply.py

The regression: a revert writes every knob, the default phosphor "green" among them, and that knob's hook recoloured the
restored state in green phosphor (green ink, the phosphor's terminal palette "phosphor-green"); colours saved as objects came back black. Presets no
longer count down or go back by themselves: a preset stays until REVERT is pressed.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from hsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

LOOK = ("theme.fg", "theme.accent", "theme.bg", "config.terminalPalette", "config.barStyle")


def call(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *args], env=env, capture_output=True, text=True).stdout.strip()


def look(env):
    return {k: json.loads(call(env, "get", k) or "null") for k in LOOK}


def wait_shell(env, timeout=30):
    t0 = time.time()
    while time.time() - t0 < timeout:
        if call(env, "inspect").startswith("{"):
            return True
        time.sleep(0.5)
    return False


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    with session("STANDARD", {"config.presetName": "STANDARD"}) as env:
        before = look(env)
        check(before["theme.fg"].lower() != "#33ff33", f"the session starts on STANDARD ({before})")
        # 1. an explicit GO BACK
        check(call(env, "preset", "PORCELAIN") == "true", "PORCELAIN is applied")
        time.sleep(3)                                    # the shell reloads 1.2 s after a preset
        check(wait_shell(env), "the shell is back after the reload")
        check(look(env) != before, "PORCELAIN changed the look")
        check(call(env, "goBack") == "true", "GO BACK is accepted")
        time.sleep(3)
        wait_shell(env)
        after = look(env)
        check(after == before, f"GO BACK restores STANDARD exactly\n       before {before}\n       after  {after}")
        check(after["config.terminalPalette"] != "phosphor-green" and after["theme.fg"].lower() != "#33ff33", "no phosphor green after going back")
        # 2. nothing goes back by itself
        call(env, "preset", "GHOST")
        time.sleep(3)
        wait_shell(env)
        after = look(env)
        time.sleep(18)
        check(look(env) == after and after != before, "a preset stays without any confirmation")
        check(call(env, "goBack") == "true", "REVERT still goes back")
        time.sleep(3)
        wait_shell(env)
        check(look(env) == before, "and restores STANDARD")

    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
