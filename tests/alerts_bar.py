#!/usr/bin/env python3
"""The critical warnings (services/Alerts.qml) in a private labwc session (tests/lsession.py): a warning turns the bar's
module red and pins a card on top of the notification stack; ACKNOWLEDGE takes the card away and leaves the module as a
red outline; a click on the module shows the card again; an acknowledged warning leaves the bar after a while (ten
minutes; here ZORIA_ALERT_QUIET_MS makes it 12 s) and comes back when its cause goes and returns; when the cause is gone,
so is the module. The warning is added
over IPC (a test session leaves the host's own state out, Alerts.hostState); the probe itself must answer. Shots go to .work/shots.

    python3 tests/alerts_bar.py
"""
import json
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"
CRIT = tuple(int(json.loads((ROOT / "presets/standard.json").read_text())["values"]["theme.critical"][i:i + 2], 16) for i in (1, 3, 5))


def reds(png, box):
    """Pixels of STANDARD's critical colour in a part of the screen."""
    im = Image.open(png).convert("RGB").crop(box)
    return sum(1 for p in im.get_flattened_data() if all(abs(a - b) <= 8 for a, b in zip(p, CRIT)))


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("standard", env_extra={"ZORIA_ALERT_QUIET_MS": "12000"}) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "alerts", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def shot(name):
            path = SHOTS / f"alerts-{name}.png"
            subprocess.run(["grim", str(path)], env=env, check=True)
            return path

        time.sleep(4)
        state = json.loads(ipc("list") or "{}")
        check(state.get("active") == [] or all(not a["key"].startswith("test") for a in state.get("active", [])), f"nothing to start with ({state})")
        size = Image.open(shot("none")).size
        bar = (0, size[1] - 70, size[0], size[1])                      # STANDARD's floating panel along the bottom
        card = (size[0] - 430, size[1] // 3, size[0], size[1] - 70)    # the notification corner above it
        quiet_bar = reds(SHOTS / "alerts-none.png", bar)

        ipc("inject", "test-battery", "BAT 4%", "Battery at 4%", "Plug in the charger: the computer switches off when it runs out.")
        time.sleep(1.5)
        state = json.loads(ipc("list"))
        check(state["pending"] == ["test-battery"] and state["shown"] == ["test-battery"], f"the warning waits for an answer ({state['pending']})")
        png = shot("pending")
        filled = reds(png, bar)
        check(filled > quiet_bar + 300, f"the bar's module is filled red ({filled} px, {quiet_bar} before)")
        pinned = reds(png, card)
        check(pinned > 200, f"a card is pinned in the corner ({pinned} px of red)")

        ipc("acknowledge", "test-battery")
        time.sleep(1.5)
        state = json.loads(ipc("list"))
        check(state["pending"] == [] and state["shown"] == [] and len(state["active"]) == 1, "ACKNOWLEDGE takes the card away, the warning stays")
        png = shot("acknowledged")
        outline = reds(png, bar)
        check(quiet_bar < outline < filled, f"the module is a red outline now ({outline} px)")
        check(reds(png, card) < pinned / 4, "and the card is gone")

        ipc("toggle")
        time.sleep(1.5)
        check(json.loads(ipc("list"))["shown"] == ["test-battery"], "a click on the module shows the card again")
        shot("reopened")
        ipc("toggle")

        time.sleep(14)                                                # 12 s, and the clock's tick (3 s)
        state = json.loads(ipc("list"))
        check(state["inBar"] == [] and len(state["active"]) == 1, f"after the quiet time the acknowledged warning leaves the bar ({state['inBar']})")
        check(reds(shot("quieted"), bar) <= quiet_bar + 20, "and its module is gone")
        ipc("clear")
        time.sleep(1.5)
        ipc("inject", "test-battery", "BAT 4%", "Battery at 4%", "Plug in the charger: the computer switches off when it runs out.")
        time.sleep(1.5)
        state = json.loads(ipc("list"))
        check(state["pending"] == ["test-battery"] and state["inBar"] == ["test-battery"], "when its cause comes back it alerts again")

        ipc("clear")
        time.sleep(1.5)
        state = json.loads(ipc("list"))
        check(state["active"] == [], "when the cause is gone the warning is gone")
        check(reds(shot("cleared"), bar) <= quiet_bar + 20, "and so is the module")

        probe = subprocess.run([str(ROOT / "bin/zoria-helper"), "alerts"], env=env, capture_output=True, text=True, timeout=30)
        check(probe.returncode == 0 and "disks" in json.loads(probe.stdout), "the probe answers in the session")
    print("alerts: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
