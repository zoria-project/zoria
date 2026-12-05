#!/usr/bin/env python3
"""The first-run welcome (PRESETS C8, modules/help/Welcome.qml), in a private Hyprland session.

    python3 tests/welcome.py

A first start opens it by itself; its four steps (look, missing, apps, keys) render; finishing it is remembered, so the
next start of the shell does not show it again; a test session that does not ask for it never sees it. The pictures of
the four steps land in .work/shots/welcome-<n>.png to be looked at.
"""
import json
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from hsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"


def call(env, target, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", target, *args], env=env, capture_output=True, text=True).stdout.strip()


def layers(env):
    return subprocess.run(["hyprctl", "layers"], env=env, capture_output=True, text=True).stdout


def wait(cond, timeout=12):
    t0 = time.time()
    while time.time() - t0 < timeout:
        if cond():
            return True
        time.sleep(0.4)
    return False


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("STANDARD", {"config.presetName": "STANDARD"}) as env:
        time.sleep(3)
        check("revish-welcome" not in layers(env), "a test session that does not ask for it never sees it")
        check(call(env, "welcome", "done") == "false", "and it is still to be shown")

    with session("STANDARD", {"config.presetName": "STANDARD"}, env_extra={"REVISH_WELCOME": "1"}) as env:
        check(wait(lambda: "revish-welcome" in layers(env)), "the first start opens it by itself")
        time.sleep(1.5)
        for step in range(4):
            call(env, "welcome", "step", str(step))
            time.sleep(1.2)
            out = SHOTS / f"welcome-{step + 1}.png"
            subprocess.run(["grim", str(out)], env=env)
            check(out.exists() and out.stat().st_size > 20000, f"step {step + 1} renders ({out.name})")
        call(env, "welcome", "finish")
        check(wait(lambda: "revish-welcome" not in layers(env), 5), "finishing closes it")
        check(call(env, "welcome", "done") == "true", "and remembers that it was shown")
        state = list(Path(env["XDG_STATE_HOME"]).glob("quickshell/by-shell/*/settings.json"))
        saved = json.loads(state[0].read_text()) if state else {}
        check(saved.get("config.welcomeDone") is True, "in the settings file")
        call(env, "welcome", "open")
        check(wait(lambda: "revish-welcome" in layers(env), 5), ">welcome opens it again")
        call(env, "welcome", "close")
        check(wait(lambda: "revish-welcome" not in layers(env), 5), "and it closes")
    log = re.sub(r"\x1b\[[0-9;]*m", "", (ROOT / ".work/shots/session.log").read_text(errors="replace"))
    bad = [line for line in log.splitlines() if "Welcome.qml" in line or "PresetGallery.qml" in line]
    check(not bad, "no warning from the welcome" + "".join("\n       " + line[:200] for line in bad[:6]))

    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
