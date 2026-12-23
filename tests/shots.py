#!/usr/bin/env python3
"""Regression screenshots of a preset in a headless Hyprland, Wayfire or labwc.

    tests/shots.py PRESET [--compositor hyprland|wayfire|labwc] [--update] [--tolerance 6.0]

Starts a private headless Hyprland (never touches your session), seeds a scratch state directory with the preset's
values from presets/<name>.json, drives the shell over IPC and grabs the bar, launcher and CONTROL with grim.
Compares each shot with tests/reference/<preset>-<view>.png (mean absolute pixel difference, 0-255) or, with
--update, writes the references. Needs hyprland, quickshell and grim, plus a GPU render node. Not part of the
unit-test run: `python3 tests/shots.py aero`.
"""
import argparse
import contextlib
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageChops, ImageStat

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl

ROOT = Path(__file__).resolve().parents[1]
REF = ROOT / "tests/reference"                      # Hyprland's; Wayfire's and labwc's in reference/wayfire and reference/labwc
FIXTURES = ROOT / "tests/fixtures/xdg"
VIEWS = [("bar", None), ("launcher", "ui:launcher"), ("control", "ui:control")]
# view, open action, close action, optional wtype arguments typed after opening
EXTRA = {}
CLOSE = {"ui:launcher": "ui:launcher", "ui:control": "ui:control"}


def bundle(name):
    """The values of one built-in preset (presets/<name>.json, through zoria-helper)."""
    sys.path.insert(0, str(ROOT / "tests/shim"))
    import presets
    return presets.bundle(name)


def fixed_apps(work):
    """XDG_DATA_DIRS and XDG_DATA_HOME for a test shell that sees the applications in tests/fixtures/xdg and none of the
    machine's: every entry of the system's data folders except `applications` is linked into a scratch folder, so icon
    themes, fonts and the rest stay as they are, and the launcher shows the same apps on every machine."""
    share = Path(work) / "share"
    share.mkdir(parents=True, exist_ok=True)
    for folder in (Path("/usr/local/share"), Path("/usr/share")):
        for entry in (folder.iterdir() if folder.is_dir() else []):
            target = share / entry.name
            if entry.name != "applications" and not (target.exists() or target.is_symlink()):
                target.symlink_to(entry)
    # and one name on every machine: the greeting and the launcher say "Re-v" and never the real name of whoever makes
    # the references (services/Avatar.qml reads it from getent passwd "$USER"). An account called re-v does exist on
    # some machines (the Victus, 2026-12-19: the glass start menu said its full name), so getent answers nothing here
    stub = Path(work) / "stub-bin"
    stub.mkdir(parents=True, exist_ok=True)
    (stub / "getent").write_text("#!/bin/sh\nexit 2\n")
    (stub / "getent").chmod(0o755)
    return {"XDG_DATA_DIRS": f"{FIXTURES}:{share}", "XDG_DATA_HOME": str(Path(work) / "data"), "USER": "re-v", "LOGNAME": "re-v",
            "PATH": f"{stub}:{ROOT / 'tests/bin'}:{os.environ.get('PATH', '/usr/bin')}"}


def diff(a, b):
    a, b = Image.open(a).convert("RGB"), Image.open(b).convert("RGB")
    if a.size != b.size:
        return 255.0
    return sum(ImageStat.Stat(ImageChops.difference(a, b)).mean) / 3


PUBLIC = {"aero": "CIRRUS", "blackout": "BLACKOUT", "terminal": "TERMINAL",
          "graphite-flow": "GRAPHITE FLOW", "porcelain": "PORCELAIN", "aurora-glass": "AURORA GLASS",
          "neon-noir": "NEON NOIR", "polar-light": "POLAR LIGHT", "bsd": "BLACK/RED",
          "nextstep": "SLAB WORKSPACE", "net-dive": "NET DIVE", "chrome-city": "CHROME CITY"}


def overrides(pairs):
    out = {}
    for item in pairs:
        k, v = item.split("=", 1)
        out[k] = json.loads(v) if v[:1] in '"[{' or v in ("true", "false") or v.replace(".", "", 1).isdigit() else v
    return out


def masks_ready(env, values, timeout=120):
    """The mono icon style draws plate icons through masks zoria-imaging mono-icons builds in the background: wait for them
    (in the session's own cache), so a shot does not depend on how far that build got, nor on the user's ~/.cache."""
    if values.get("config.iconStyle") != "mono":
        return
    cache = Path(env.get("XDG_CACHE_HOME", "/nonexistent")) / "zoria/mono-icons"
    t0 = time.time()
    while time.time() - t0 < timeout:
        if list(cache.glob("*/index.json")):
            time.sleep(2)                                  # the shell reads the index when the build reports it
            return
        time.sleep(0.5)


def shoot(env, a, refs, values=None):
    """Every view of the preset: open it, grab the screen, compare with (or, --update, write) the reference in `refs`."""
    masks_ready(env, values or {})
    code = 0
    out = Path(tempfile.mkdtemp(prefix="zoria-shot-"))
    for view, action, close, *typed in [(v, act, CLOSE.get(act)) for v, act in VIEWS] + EXTRA.get(a.preset.lower(), []):
        if action:
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "run", action], env=env, capture_output=True)
            time.sleep(2)
            if typed:
                subprocess.run(["wtype", "-k", "Shift_L", "-s", "250", *typed[0]], env=env, capture_output=True)    # the first key of a wtype call is lost
                time.sleep(1.5)
        shot = out / f"{a.preset}{a.tag}-{view}.png"
        for _ in range(6):                             # a frame grabbed before the first paint is all black: grab again
            subprocess.run(["grim", str(shot)], env=env, check=True)
            if ImageStat.Stat(Image.open(shot).convert("L")).mean[0] > 0.5:
                break
            time.sleep(1.5)
        ref = refs / shot.name
        keep = ROOT / ".work/shots" / ("" if a.compositor == "hyprland" else a.compositor)
        if a.tag:
            keep.mkdir(parents=True, exist_ok=True)
            shutil.copy(shot, keep / shot.name)
            print("saved", (keep / shot.name).relative_to(ROOT))
        elif a.update:
            refs.mkdir(parents=True, exist_ok=True)
            shutil.copy(shot, ref)
            print("updated", ref.relative_to(ROOT))
        elif not ref.exists():
            print(f"MISSING  {view}: no reference ({ref.relative_to(ROOT)}); run with --update")
            code = 1
        else:
            d = diff(shot, ref)
            ok = d <= a.tolerance
            print(f"{'ok     ' if ok else 'DIFFERS'}  {view}: mean difference {d:.2f} (limit {a.tolerance})")
            if not ok:
                keep.mkdir(parents=True, exist_ok=True)
                shutil.copy(shot, keep / shot.name)
                code = 1
        if action:
            subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "run", close or action], env=env, capture_output=True)
            time.sleep(1)
    shutil.rmtree(out, ignore_errors=True)
    return code


def other_compositor(a, name, values):
    """Wayfire and labwc: their private sessions (tests/wsession.py, tests/lsession.py) with the fixed applications."""
    work = Path(tempfile.mkdtemp(prefix="zoria-shots-"))
    try:
        if a.compositor == "wayfire":
            from wsession import session
        else:
            from lsession import session
        with session(name, values, env_extra=fixed_apps(work)) as env:
            env["TZ"] = "UTC"
            time.sleep(4)
            return shoot(env, a, REF / a.compositor, values)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("preset")
    ap.add_argument("--compositor", choices=("hyprland", "wayfire", "labwc"), default="hyprland")
    ap.add_argument("--update", action="store_true")
    ap.add_argument("--tolerance", type=float, default=6.0)
    ap.add_argument("--set", action="append", default=[], metavar="KEY=VALUE", help='override a value, e.g. config.glassTint="#4FA85A"')
    ap.add_argument("--tag", default="", help="suffix for the shot names (use with --set; skips the reference comparison)")
    a = ap.parse_args()
    name = PUBLIC.get(a.preset.lower(), a.preset.upper().replace("-", " "))   # sky-glass: CIRRUS
    values = bundle(name)
    values["config.screensaverMinutes"] = 0          # a test session has no input: no screensaver over it
    values["config.presetScene"] = ""
    values["config.presetWallpaper"] = ""            # the shell's own surfaces are compared, not the preset's desktop picture
    values.update(overrides(a.set))
    if a.compositor != "hyprland":
        return other_compositor(a, name, values)
    work = Path(tempfile.mkdtemp(prefix="zoria-shots-"))
    procs = []
    code = 0
    es = contextlib.ExitStack()
    try:
        st = es.enter_context(wl.stack(work, wl.base_config(work)))    # a private host, Hyprland nested in it, a virtual output
        base = {k: v for k, v in st["env"].items() if k != "DBUS_SESSION_BUS_ADDRESS"}
        env = {**base, "XDG_STATE_HOME": str(work / "state"), "XDG_CACHE_HOME": str(work / "cache"), "ZORIA_NOTES_DIR": str(work / "notes"), "ZORIA_JOURNAL_DIR": str(work / "journal"), "ZORIA_SSH_DIR": str(work / "ssh"), "SSH_AUTH_SOCK": str(work / "no-agent.sock"), "GNUPGHOME": str(work / "gnupg"), "ZORIA_GRINDER_DIR": str(work / "grinder"),
               "XDG_CONFIG_HOME": str(work / "config"), "ZORIA_BASE_CONFIG_HOME": str(work / "config"), "ZORIA_COMPOSITOR": "hyprland",
               "XDG_CURRENT_DESKTOP": "Hyprland", "QT_QPA_PLATFORM": "wayland", "TZ": "UTC", **fixed_apps(work)}
        # A private session bus: the shell registers as the notification server there, and nothing of yours is touched.
        bus = subprocess.Popen(["dbus-daemon", "--config-file", str(ROOT / "tests/dbus-quiet.conf"), "--nofork", "--print-address"], stdout=subprocess.PIPE, text=True)
        procs.append(bus)
        env["DBUS_SESSION_BUS_ADDRESS"] = bus.stdout.readline().strip()
        # Two passes: the first learns the shell id (its state directory), the second runs with the preset.
        log = work / "qs.log"
        first = subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=open(log, "w"), stderr=subprocess.STDOUT)
        time.sleep(4)
        first.send_signal(signal.SIGTERM)
        first.wait(10)
        shell_id = re.search(r'Shell ID: "([^"]+)"', re.sub(r"\x1b\[[0-9;]*m", "", log.read_text())).group(1)
        state = work / "state/quickshell/by-shell" / shell_id
        state.mkdir(parents=True, exist_ok=True)
        (state / "settings.json").write_text(json.dumps(values))
        procs.append(wl.own_shell(env, subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=open(work / "qs2.log", "w"), stderr=subprocess.STDOUT)))
        t0 = time.time()
        while time.time() - t0 < 90:                       # wait for the shell itself, not for a fixed time
            r = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "inspect"], env=env, capture_output=True, text=True)
            layers = subprocess.run(["hyprctl", "layers"], env=env, capture_output=True, text=True).stdout
            if r.stdout.strip().startswith("{") and "namespace: dock" in layers:
                break
            time.sleep(1.5)
        time.sleep(3)
        # The pointer decides which row is hovered, and a hovered row is the selected one: park it in the corner.
        wl.move_cursor(env, 1279, 719)
        wl.dismiss_notices(env)
        code = shoot(env, a, REF, values)
    finally:
        try:                                               # keep the shell's own log: QML warnings explain a wrong picture
            keep = ROOT / ".work/shots"
            keep.mkdir(parents=True, exist_ok=True)
            shutil.copy(work / "qs2.log", keep / f"{a.preset}{a.tag}.log")
        except OSError:
            pass
        for p in procs:
            p.terminate()
        for p in procs:
            try:
                p.wait(8)
            except subprocess.TimeoutExpired:
                p.kill()
        es.close()
        shutil.rmtree(work, ignore_errors=True)
    return code


if __name__ == "__main__":
    sys.exit(main())
