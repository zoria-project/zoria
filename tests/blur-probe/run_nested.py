#!/usr/bin/env python3
"""Capture the blur probe in a temporary compositor nested in the current Wayland session."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time


PROBE = Path(__file__).resolve().parent


def stop(process):
    if process is None or process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=4)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compositor", choices=("hyprland", "wayfire"))
    parser.add_argument("screenshot", type=Path)
    parser.add_argument("--wayfire-rule", action="store_true", help="Test the Wayfire blur-by-default fallback")
    args = parser.parse_args()
    if not os.environ.get("WAYLAND_DISPLAY"):
        parser.error("Run from an existing Wayland session")
    if args.wayfire_rule and args.compositor != "wayfire":
        parser.error("--wayfire-rule only applies to Wayfire")

    runtime = Path(os.environ["XDG_RUNTIME_DIR"])
    before = set(runtime.glob("wayland-*"))
    with tempfile.TemporaryDirectory(prefix="revish-blur-probe-") as tmp:
        if os.environ.get("REVISH_ALLOW_NESTED") != "1":
            raise SystemExit("run_nested.py opens a compositor as a window inside the CURRENT desktop session (it inherits "
                             "WAYLAND_DISPLAY). Set REVISH_ALLOW_NESTED=1 only when you want that; the tests in tests/ use "
                             "tests/privatewl.py instead.")
        work = Path(tmp)
        env = dict(os.environ)
        env.update(XDG_CONFIG_HOME=str(work / "config"), XDG_STATE_HOME=str(work / "state"),
                   XDG_CACHE_HOME=str(work / "cache"), LIBGL_ALWAYS_SOFTWARE="1",
                   REVISH_BLUR_PROBE_PATTERN="1", QT_QPA_PLATFORM="wayland")
        if args.compositor == "hyprland":
            config = work / "hyprland.conf"
            config.write_text("monitor = ,preferred,auto,1\ndecoration {\n blur {\n"
                              "  enabled = true\n  size = 8\n  passes = 3\n }\n}\n")
            env.update(HYPRLAND_NO_SD_VARS="1", HYPRLAND_NO_SD_TARGET="1", HYPRLAND_NO_RT="1",
                       AQ_NO_KMS_REQUIREMENT="1")
            command = ["Hyprland", "-c", str(config)]
        else:
            config = work / "wayfire.ini"
            rule = 'blur_by_default = type is "layer-shell"\n' if args.wayfire_rule else ""
            config.write_text("[core]\nplugins = blur\n\n[blur]\nmethod = kawase\n" + rule)
            env.update(WLR_BACKENDS="wayland", WLR_WL_OUTPUTS="1", WLR_RENDERER="gles2")
            command = ["wayfire", "-c", str(config)]

        compositor = None
        shell = None
        try:
            with (work / "compositor.log").open("w") as log:
                compositor = subprocess.Popen(command, env=env, stdout=log, stderr=subprocess.STDOUT)
                socket = None
                for _ in range(60):
                    if compositor.poll() is not None:
                        break
                    sockets = [path for path in runtime.glob("wayland-*")
                               if path not in before and path.is_socket()]
                    if sockets:
                        socket = sockets[0]
                        break
                    time.sleep(0.2)
                if socket is None:
                    raise RuntimeError("Nested compositor did not open a socket:\n"
                                       + (work / "compositor.log").read_text()[-2500:])
                env["WAYLAND_DISPLAY"] = socket.name
                info = subprocess.run(["wayland-info"], env=env, capture_output=True,
                                      text=True, timeout=5, check=True)
                protocol = "ext_background_effect_manager_v1" in info.stdout
                with (work / "quickshell.log").open("w") as qlog:
                    shell = subprocess.Popen(["qs", "-p", str(PROBE)], env=env,
                                             stdout=qlog, stderr=subprocess.STDOUT)
                    time.sleep(2)
                    if shell.poll() is not None:
                        raise RuntimeError("Probe exited:\n" + (work / "quickshell.log").read_text())
                    args.screenshot.parent.mkdir(parents=True, exist_ok=True)
                    subprocess.run(["grim", str(args.screenshot)], env=env,
                                   capture_output=True, text=True, timeout=8, check=True)
                print(f"{args.compositor}: protocol={protocol} screenshot={args.screenshot}")
                print("probe log:\n" + (work / "quickshell.log").read_text()[-900:])
                if args.wayfire_rule:
                    print("compositor blur log:\n" + "\n".join(
                        line for line in (work / "compositor.log").read_text().splitlines()
                        if "blur" in line.lower())[-900:])
        finally:
            stop(shell)
            stop(compositor)


if __name__ == "__main__":
    main()
