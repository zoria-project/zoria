#!/usr/bin/env python3
"""More than one screen, in a private headless Hyprland: a second output at a fractional scale, then unplugged and plugged again.

    python3 tests/multimonitor.py

Every other test runs on one 1280x720 output at scale 1. Here a second headless output is created next to it at scale
1.5 (Hyprland rounds that to the nearest scale it can use), and the shell must put its bar and wallpaper on both, give
the bar the new screen's full logical width, and survive the output being removed and added back: a real unplug.
"""
import json
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from hsession import session  # noqa: E402
from runtime_warnings import KNOWN  # noqa: E402
from shots import ROOT  # noqa: E402

SECOND = "HDMI-A-9"


def hypr(env, *args):
    r = subprocess.run(["hyprctl", *args], env=env, capture_output=True, text=True)
    return (r.stdout + r.stderr).strip()


def monitors(env):
    return {m["name"]: m for m in json.loads(hypr(env, "monitors", "-j"))}


def layers(env):
    """monitor -> namespace -> its layer entry (the shell's own surfaces only)."""
    out = {}
    for name, body in json.loads(hypr(env, "layers", "-j")).items():
        out[name] = {layer["namespace"]: layer for level in body.get("levels", {}).values() for layer in level
                     if layer["namespace"] in ("dock", "revish-wallpaper")}
    return out


def settle(env, want, tries=30):
    """Until the layers of the monitors named in `want` all hold the shell's surfaces."""
    for _ in range(tries):
        time.sleep(1)
        try:
            seen = layers(env)
        except ValueError:
            continue
        if all(len(seen.get(name, {})) >= 2 for name in want):
            return seen
    return layers(env)


def alive(env):
    r = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "inspect"], env=env, capture_output=True, text=True)
    return r.stdout.strip().startswith("{")


def bar_inset(preset="STANDARD"):
    """Both sides' gap round the bar: a tonal panel floats barMargin from the edges (Config.barInset), else none."""
    from shots import bundle
    v = bundle(preset)
    inset = int(v.get("config.barMargin", 0)) if v.get("config.tonal") or v.get("config.desktopLayout") not in ("panel", "bottom-panel") else 0
    if v.get("config.barIslands"):                     # as pieces the bar floats at least 8 px off every edge (Bar.qml)
        inset = max(inset, 8)
    return 2 * inset


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    with session("STANDARD") as env:
        first = next(iter(monitors(env)))
        check(list(monitors(env)) == [first], f"the session starts with one output ({first})")
        base = settle(env, [first])
        check(len(base.get(first, {})) == 2, "the bar and the wallpaper are on the first output")

        for round_ in (1, 2):                                   # plugged in, unplugged, plugged in again
            hypr(env, "output", "create", "headless", SECOND)
            time.sleep(2)
            wl.set_monitor(env, SECOND, "1280x720@60", "1280x0", 1.5)
            seen = settle(env, [first, SECOND])
            now = monitors(env)
            check(SECOND in now, f"round {round_}: the second output exists")
            scale = now.get(SECOND, {}).get("scale", 0)
            check(1.4 <= scale <= 1.7, f"round {round_}: it runs at a fractional scale ({scale})")
            check(set(seen.get(SECOND, {})) == set(seen.get(first, {})) and len(seen.get(SECOND, {})) == 2,
                  f"round {round_}: the same surfaces are on both outputs")
            bar = seen.get(SECOND, {}).get("dock")
            logical = round(1280 / scale) - bar_inset() if scale else 0
            check(bool(bar) and abs(bar["w"] - logical) <= 2, f"round {round_}: the bar spans the new screen's logical width, less its gaps ({bar and bar['w']} of {logical})")
            check(alive(env), f"round {round_}: the shell answers with two outputs")

            hypr(env, "output", "remove", SECOND)
            time.sleep(3)
            check(SECOND not in monitors(env), f"round {round_}: the output is gone after the unplug")
            after = layers(env)
            check(alive(env) and len(after.get(first, {})) == 2, f"round {round_}: the shell and the first output's surfaces survive the unplug")

    log = re.sub(r"\x1b\[[0-9;]*m", "", (ROOT / ".work/shots/session.log").read_text(errors="replace"))
    bad = [l for l in log.splitlines() if re.search(r"\b(WARN|ERROR)\b", l) and not KNOWN.search(l)]
    check(not bad, "no warning while outputs came and went" + "".join("\n       " + l[:200] for l in bad[:6]))
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
