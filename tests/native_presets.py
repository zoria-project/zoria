#!/usr/bin/env python3
"""Every preset's generated compositor config must load without errors, headless, on both compositors.

    python3 tests/native_presets.py [preset ...]        default: all presets with frame tokens

Nothing here starts the shell or a session script (the adapters leave autostart out of files written with --out).
"""
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests/shim"))
from apply import apply  # noqa: E402
from tokens import PRESETS  # noqa: E402
import privatewl as wl  # noqa: E402

RUN = Path(tempfile.mkdtemp(prefix="zoria-run-"))           # a runtime folder of its own (0700), never the real /run/user


def clean_env():
    env = {**os.environ, "XDG_RUNTIME_DIR": str(RUN)}
    for k in ("WAYLAND_DISPLAY", "DISPLAY", "HYPRLAND_INSTANCE_SIGNATURE", "WAYFIRE_SOCKET"):
        env.pop(k, None)
    return env


def hyprland(work, preset):
    with wl.stack(work, wl.preset_config(work, preset)) as st:       # a private host, Hyprland nested in it, a virtual output
        return subprocess.run(["hyprctl", "configerrors"], env=st["env"], capture_output=True, text=True).stdout.strip()


def wayfire(work, preset):
    ini = work / f"{preset}.ini"
    apply("wayfire", preset, out=str(ini))
    log = work / f"{preset}.log"
    wf = subprocess.Popen(["wayfire", "-c", str(ini), "-d"], env={**clean_env(), "WLR_BACKENDS": "headless", "WLR_LIBINPUT_NO_DEVICES": "1",
                          "WLR_RENDERER": "gles2", "WLR_RENDER_DRM_DEVICE": wl.render_node()}, stdout=open(log, "w"), stderr=subprocess.STDOUT)
    try:
        time.sleep(3.5)
        # not about the preset: :0 belongs to a running X11 desktop; and a headless Wayfire asking EGL to list devices gets
        # EGL_BAD_ALLOC on some drivers (it then renders on the node it was given, as every other test here shows)
        known = ("Failed to bind socket @/tmp/.X11-unix/X", "eglQueryDevicesEXT")
        return [l[:170] for l in log.read_text().splitlines() if l.startswith("EE") and not any(k in l for k in known)]
    finally:
        wf.terminate()
        wf.wait(10)


def main():
    presets = sys.argv[1:] or sorted(PRESETS)
    ok = True
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        for p in presets:
            h, w = hyprland(work, p), wayfire(work, p)
            print(f"{p:14s} hyprland errors: {h or 'none'}   wayfire error lines: {len(w)}")
            for line in w[:3]:
                print("   ", line)
            ok &= h == "" and not w
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
