#!/usr/bin/env python3
"""The first-run welcome (PRESETS C8, modules/help/Welcome.qml), in a private Hyprland session.

    python3 tests/welcome.py

A first start opens it by itself; its seven pages render; the keys choose a preset (the shell loads again and the welcome
comes back on the same page), a wallpaper, one part of another preset, and hand a line to the launcher; leaving it is
remembered, so the next start does not show it again; a test session that does not ask for it never sees it. The pictures
of the pages land in .work/shots/welcome-<n>.png to be looked at.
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
        check("zoria-welcome" not in layers(env), "a test session that does not ask for it never sees it")
        check(call(env, "welcome", "done") == "false", "and it is still to be shown")

    with session("STANDARD", {"config.presetName": "STANDARD"}, env_extra={"ZORIA_WELCOME": "1"}) as env:
        check(wait(lambda: "zoria-welcome" in layers(env)), "the first start opens it by itself")
        time.sleep(1.5)
        for step in range(7):
            call(env, "welcome", "step", str(step))
            time.sleep(1.0)
            out = SHOTS / f"welcome-{step + 1}.png"
            subprocess.run(["grim", str(out)], env=env)
            check(out.exists() and out.stat().st_size > 20000, f"page {step + 1} renders ({out.name})")
        page = lambda: call(env, "welcome", "page")
        # a keyboard that stays, as a real one does: Hyprland drops the focus when the seat's only one (each wtype) goes
        keyboard = subprocess.Popen(["wtype", "-s", "600000"], env=env)
        time.sleep(0.5)

        def key(*names):                                          # the first key of a wtype call is lost
            subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", *[a for n in names for a in ("-k", n, "-s", "120")]], env=env)
            time.sleep(0.3)
        saved = lambda: next((json.loads(p.read_text()) for p in Path(env["XDG_STATE_HOME"]).glob("quickshell/by-shell/*/settings.json")), {})
        key("Prior", "Prior")
        check(page() == "4", f"PageUp goes back ({page()})")
        key("2")
        check(page() == "1", f"a number goes to its page ({page()})")
        key("Right", "Return")                                    # STANDARD's neighbour: VESPER
        check(wait(lambda: saved().get("config.presetName") == "VESPER"), "Enter wears the preset beside")
        time.sleep(1.5)
        check(wait(lambda: page() == "1" and "zoria-welcome" in layers(env)), f"the shell loaded again and the welcome stands on the same page ({page()})")
        time.sleep(1)
        key("Tab")
        check(page() == "2", f"Tab goes on ({page()})")
        key("Home", "l", "Right", "Return")
        check(wait(lambda: "redline-matrices" in call(env, "wall", "now")), f"Enter puts the wallpaper up ({call(env, 'wall', 'now')})")
        key("p")
        check(wait(lambda: "vesper" in call(env, "wall", "now")), "P brings the preset's own back")
        key("Tab", "Down")
        font = saved().get("theme.bg")
        key("Right")                                              # the colours from the next preset
        check(wait(lambda: saved().get("theme.bg") != font), f"a part comes from another preset ({font} -> {saved().get('theme.bg')})")
        key("Up", *["Down"] * 14)
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "3*17"], env=env)
        time.sleep(0.4)
        check(page() == "3", "digits typed into the line do not turn the page")
        subprocess.run(["grim", str(SHOTS / "welcome-try.png")], env=env)
        key("Return")
        check(wait(lambda: "zoria-welcome" not in layers(env)), "the line goes to the launcher")
        time.sleep(1)
        subprocess.run(["grim", str(SHOTS / "welcome-launcher.png")], env=env)
        key("Escape")
        check(wait(lambda: page() == "3"), f"and the welcome comes back after it ({page()})")
        time.sleep(0.6)
        key("Escape")
        keyboard.kill()
        check(wait(lambda: "zoria-welcome" not in layers(env), 5), "Esc closes it")
        check(call(env, "welcome", "done") == "true", "and remembers that it was shown")
        state = list(Path(env["XDG_STATE_HOME"]).glob("quickshell/by-shell/*/settings.json"))
        saved = json.loads(state[0].read_text()) if state else {}
        check(saved.get("config.welcomeDone") is True, "in the settings file")
        call(env, "welcome", "open")
        check(wait(lambda: "zoria-welcome" in layers(env), 5), ">welcome opens it again")
        check(wait(lambda: page() == "0", 5), "from the first page")
        call(env, "welcome", "close")
        check(wait(lambda: "zoria-welcome" not in layers(env), 5), "and it closes")
    log = re.sub(r"\x1b\[[0-9;]*m", "", (ROOT / ".work/shots/session.log").read_text(errors="replace"))
    bad = [line for line in log.splitlines() if "/help/Welcome" in line or "welcomeText" in line]
    check(not bad, "no warning from the welcome" + "".join("\n       " + line[:200] for line in bad[:6]))

    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
