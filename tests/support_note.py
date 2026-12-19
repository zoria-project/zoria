#!/usr/bin/env python3
"""A word about support (ROADMAP 202; services/Support.qml), in a private Hyprland session.

    python3 tests/support_note.py

A fresh account: the first start is written down and nothing is said. An account a week old: still nothing. Forty days
old: the word is said once, in FATHOM's history, and written down; asked again at once, it stays quiet (half a year
between two). With the switch off, nothing, however old.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from hsession import session  # noqa: E402

fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def main():
    with session("STANDARD", {"config.presetName": "STANDARD"}) as env:
        def ipc(*a):
            r = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30)
            return r.stdout.strip()

        def state():
            t0 = time.time()
            while time.time() - t0 < 20:
                try:
                    s = json.loads(ipc("support", "supportState") or "{}")
                    if s.get("loaded"):
                        return s
                except json.JSONDecodeError:
                    pass
                time.sleep(0.5)
            return {}

        def said():
            r = subprocess.run(["pgrep", "-f", "A word about support"], env=env, capture_output=True, text=True)
            return r.returncode == 0

        s = state()
        now = time.time() * 1000
        check(abs(s.get("first", 0) - now) < 120000 and s.get("last") == 0 and not s.get("due"),
              f"a fresh account: its first start written down, nothing said ({s})")
        files = list((Path(env["XDG_STATE_HOME"]) / "quickshell/by-shell").glob("*/support.json"))
        check(bool(files) and json.loads(files[0].read_text()).get("first", 0) > 0, "and kept in the state folder")

        s = json.loads(ipc("support", "supportAge", "7"))
        check(s.get("last") == 0 and not said(), "a week old: still nothing")

        s = json.loads(ipc("support", "supportAge", "40"))
        time.sleep(1.5)
        check(s.get("last", 0) > 0 and said(), "forty days old: the word is said once")
        check(json.loads(files[0].read_text()).get("last", 0) > 0, "and written down")
        subprocess.run(["pkill", "-f", "A word about support"], env=env)

        s = json.loads(ipc("support", "supportAge", "41"))
        time.sleep(1.0)
        check(not s.get("due") and not said(), "asked again at once: quiet, half a year between two")

        ipc("action", "setting", "config.supportNote", "false")
        time.sleep(1.0)
        s = json.loads(ipc("support", "supportAge", "4000"))
        check(not s.get("on") and not s.get("due"), "the switch off: nothing, however old")

    print("support-note: all good" if not fails else "FAILED: " + "; ".join(fails))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
