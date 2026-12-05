#!/usr/bin/env python3
"""Look at one preset on a private headless Hyprland: probe.py PRESET OUT.png [ACTION ...] [--layers] [--keys TEXT]

Each ACTION is passed to `qs ipc call action run`; the screen is grabbed after the last one. Used while building a
preset to see what the shell draws, without a reference to compare against.
"""
import argparse
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from hsession import session, ROOT  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("preset")
    ap.add_argument("out")
    ap.add_argument("actions", nargs="*")
    ap.add_argument("--layers", action="store_true", help="print the layer-shell surfaces")
    ap.add_argument("--keys", action="append", default=[], help="typed with wtype after the actions")
    ap.add_argument("--special", action="append", default=[], help="a key pressed with wtype -k")
    ap.add_argument("--set", action="append", default=[], metavar="KEY=JSON")
    ap.add_argument("--env", action="append", default=[], metavar="KEY=VALUE", help="extra environment for the shell")
    ap.add_argument("--ipc", action="append", default=[], metavar="TARGET FUNCTION [ARG]", help="a raw `qs ipc call` after the actions")
    ap.add_argument("--cursor", metavar="X,Y", help="move the pointer here after the actions")
    ap.add_argument("--park", action="store_true", help="park the pointer in the bottom right corner first")
    ap.add_argument("--delay", type=float, default=0.0, help="seconds to wait after the shell is up, before the first action")
    ap.add_argument("--settle", type=float, default=2.0)
    a = ap.parse_args()
    import json
    extra = {k: json.loads(v) for k, v in (s.split("=", 1) for s in a.set)}
    with session(a.preset, extra, dict(e.split("=", 1) for e in a.env)) as env:
        time.sleep(a.delay)
        if a.park:
            wl.move_cursor(env, 1279, 719)
        for act in a.actions:
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "run", act], env=env, capture_output=True)
            time.sleep(a.settle)
        for call in a.ipc:
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *call.split()], env=env, capture_output=True)
            time.sleep(a.settle)
        if a.cursor:
            wl.move_cursor(env, *a.cursor.split(","))
            time.sleep(1.5)
        for text in a.keys:
            subprocess.run(["wtype", "-k", "Shift_L", "-s", "250", text], env=env, capture_output=True)
            time.sleep(0.8)
        if a.special:
            # wtype loses the first key of every invocation (its virtual keyboard is not ready yet): lead with a harmless one
            # and send all the keys in one go
            args = ["wtype", "-k", "Shift_L"]
            for key in a.special:
                args += ["-s", "250", "-k", key]
            subprocess.run(args, env=env, capture_output=True)
            time.sleep(1.0)
        r = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "inspect"], env=env, capture_output=True, text=True)
        print("inspect:", r.stdout.strip()[-200:])
        if a.layers:
            print(subprocess.run(["hyprctl", "monitors"], env=env, capture_output=True, text=True).stdout)
            print(subprocess.run(["hyprctl", "layers"], env=env, capture_output=True, text=True).stdout)
        out = Path(a.out)
        out.parent.mkdir(parents=True, exist_ok=True)
        for _ in range(6):
            subprocess.run(["grim", str(out)], env=env, check=True)
            from PIL import Image, ImageStat
            if ImageStat.Stat(Image.open(out).convert("L")).mean[0] > 0.3:
                break
            time.sleep(1.5)
        print("saved", out)


if __name__ == "__main__":
    main()
