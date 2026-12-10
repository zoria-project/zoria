#!/usr/bin/env python3
"""PARTS and MY CHANGES (PRESETS 0.15) in a private session.

    python3 tests/parts.py

Applies a preset, takes single slots from other presets, and reads back where each slot comes from and which knobs differ.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from hsession import session  # noqa: E402
from shots import ROOT  # noqa: E402


def call(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *args], env=env, capture_output=True, text=True).stdout.strip()


def parts(env):
    return json.loads(call(env, "parts"))


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    with session("PORCELAIN", {"config.presetName": "PORCELAIN"}) as env:
        p = parts(env)
        check(all(v == "PORCELAIN" for v in p.values()), f"every slot follows the applied preset {p}")
        check(json.loads(call(env, "overrides")) == [], "nothing differs from the preset to start with")
        check(call(env, "slot", "palette", "GHOST") == "true", "a slot can be taken from another preset")
        time.sleep(1.5)
        p = parts(env)
        check(p["palette"] == "GHOST", f"the palette now comes from GHOST ({p['palette']})")
        check(p["structure"] == "PORCELAIN" and p["type"] == "PORCELAIN", "the other slots stay on the preset")
        over = json.loads(call(env, "overrides"))
        check(len(over) > 8 and all(k.startswith(("theme.", "config.")) for k in over), f"MY CHANGES lists the palette knobs ({len(over)})")
        call(env, "slot", "palette", "PORCELAIN")
        time.sleep(1.5)
        check(parts(env)["palette"] == "PORCELAIN" and json.loads(call(env, "overrides")) == [], "taking the slot back clears the changes")
        call(env, "slot", "motion", "GHOST")
        call(env, "slot", "type", "SKY GLASS")
        time.sleep(1.5)
        p = parts(env)
        check(p["motion"] == "GHOST" and p["type"] == "SKY GLASS", f"several slots can come from several presets ({p['motion']}, {p['type']})")
        check(call(env, "slot", "palette", "NO SUCH PRESET") == "false", "an unknown preset is refused")
        call(env, "slot", "frame", "SLAB WORKSPACE")
        time.sleep(1.5)
        check(parts(env)["frame"] == "SLAB WORKSPACE", "the Native frame slot takes the shell geometry and names the compositor source")

    # a settings file from before the shell remembered the applied preset: the preset is recognised from the values,
    # so the settings window compares with it and not with the shipped defaults
    with session("PORCELAIN", {"theme.opacityBar": 0.8}) as env:
        p = parts(env)
        check(p.get("structure") == "PORCELAIN", f"without config.presetName the preset is recognised {p}")
        changed = json.loads(call(env, "overrides"))
        check(changed == ["theme.opacityBar"], f"and only what differs from it counts as changed {changed}")
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
