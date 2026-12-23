#!/usr/bin/env python3
"""SYSADMIN among real windows, in a headless Wayfire of its own (its stipc plugin gives the keys): a program's windows make
one task, F5 brings one to the front, F1 asks all of them to close, and nothing is ended before what is picked is checked to
be this test's own program.

    python3 tests/windows.py PROGRAM [picture.png]
"""
import json
import os
import re
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

prog, shot = Path(sys.argv[1]).resolve(), sys.argv[2] if len(sys.argv) > 2 else ""
work, run = Path(tempfile.mkdtemp(prefix="sawork", dir="/tmp")), Path(tempfile.mkdtemp(prefix="sa", dir="/tmp"))
(work / "home/.local/state/zoria").mkdir(parents=True)
if os.environ.get("THEME"):
    (work / "home/.local/state/zoria/app-theme.json").write_text(Path(os.environ["THEME"]).read_text())
node = next((str(n) for n in sorted(Path("/dev/dri").glob("renderD*")) if Path(f"/sys/class/drm/{n.name}/device/vendor").read_text().strip() != "0x10de"), "")
base = {k: os.environ[k] for k in ("PATH", "USER", "XDG_DATA_DIRS") if k in os.environ}
base |= {"HOME": str(work / "home"), "XDG_RUNTIME_DIR": str(run), "LANG": "C.UTF-8", "SHELL": "/bin/sh", "XDG_CURRENT_DESKTOP": "Wayfire"}
fails, procs = [], []


def ok(good, what):
    print("ok   " if good else "FAIL ", what, flush=True)
    good or fails.append(what)


def start(*cmd, **kw):
    p = subprocess.Popen(cmd, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True, **kw)
    procs.append(p)
    return p


def call(method, data=None):
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(3)
    s.connect(env["WAYFIRE_SOCKET"])
    b = json.dumps({"method": method, "data": data or {}}).encode()
    s.sendall(struct.pack("<I", len(b)) + b)
    f = s.makefile("rb")
    return json.loads(f.read(struct.unpack("<I", f.read(4))[0]))


def key(k, *mods):
    for m in mods:
        call("stipc/feed_key", {"key": m, "state": True})
    for down in (True, False):
        call("stipc/feed_key", {"key": k, "state": down})
    for m in mods:
        call("stipc/feed_key", {"key": m, "state": False})
    time.sleep(0.08)


def state():
    return json.loads(subprocess.run([str(prog), "--state"], env=env, capture_output=True, text=True).stdout or "{}")


def until(f, t=10):
    end = time.time() + t
    while time.time() < end:
        if f():
            return True
        time.sleep(0.2)
    return False


def views(app):
    return [v for v in call("window-rules/list-views") if v.get("app-id") == app]


OURS = ("sysadmin", "zoria-sysadmin")          # by itself, and as ZORIA builds it


def focused():
    return next((v["app-id"] for v in call("window-rules/list-views") if v.get("activated") and v.get("role") == "toplevel"), "")


try:
    bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address"], env=base, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    procs.append(bus)
    env = base | {"DBUS_SESSION_BUS_ADDRESS": bus.stdout.readline().strip()}
    (work / "wayfire.ini").write_text("[core]\nplugins = ipc ipc-rules stipc place wm-actions\n[input]\nkb_repeat_rate = 0\n[output:HEADLESS-1]\nmode = 1600x980\n")
    log = work / "wayfire.log"
    procs.append(subprocess.Popen(["wayfire", "-c", str(work / "wayfire.ini")], stdout=open(log, "w"), stderr=subprocess.STDOUT, start_new_session=True,
                                  env=env | {"WLR_BACKENDS": "headless", "WLR_LIBINPUT_NO_DEVICES": "1", "WLR_RENDERER": "gles2", "WLR_RENDER_DRM_DEVICE": node, "WLR_HEADLESS_OUTPUTS": "1"}))
    name = lambda: re.search(r"Using socket name (\S+)", log.read_text(errors="replace"))
    if not until(name, 20):
        sys.exit("the private Wayfire did not start")
    env |= {"WAYLAND_DISPLAY": name().group(1), "WAYFIRE_SOCKET": str(run / f"wayfire-{name().group(1)}-.socket"), "QT_QPA_PLATFORM": "wayland"}
    assert until(lambda: Path(env["WAYFIRE_SOCKET"]).exists())
    time.sleep(1)
    one, two = "org.satest.one", "org.satest.two"
    first = [start("foot", "-a", one, "-T", t, "sleep", "600") for t in ("Alpha", "Beta")]
    other = start("foot", "-a", two, "-T", "Gamma", "sleep", "600")
    ok(until(lambda: len(views(one)) == 2 and len(views(two)) == 1), "three windows of two programs are open")
    panel = start(str(prog), "tasks")
    ok(until(lambda: focused() in OURS, 15), "SYSADMIN opens in front")
    time.sleep(1.5)

    def pick(letters, want):
        key("KEY_F", "KEY_LEFTCTRL")
        for c in letters:
            key("KEY_" + c.upper())
        time.sleep(0.4)
        key("KEY_ENTER")
        until(lambda: state().get("selected") == want, 5)
        return state().get("selected")

    got = pick("gamma", f"t:app:{two}")
    ok(got == f"t:app:{two}", f"found by its window's title ({got})")
    if got == f"t:app:{two}":
        key("KEY_F5")
        ok(until(lambda: focused() == two, 4), "F5 brings its window to the front")
        subprocess.run([str(prog), "--toggle"], env=env)
        ok(until(lambda: focused() in OURS, 4) and state().get("visible"), "--toggle while another window is in front brings it up")
    subprocess.run([str(prog), "--show"], env=env)
    ok(until(lambda: focused() in OURS, 4), "--show brings the one that runs back")
    key("KEY_ESC")
    time.sleep(0.3)
    if state().get("visible") is False:                      # Esc without a filter closes: open again
        subprocess.run([str(prog), "--show"], env=env)
        until(lambda: focused() in OURS, 4)
    got = pick("alpha", f"t:app:{one}")
    if got != f"t:app:{one}":                                # two windows: the note says how many, so it is found by its name
        key("KEY_ESC")
        got = pick("one", f"t:app:{one}")
    ok(got == f"t:app:{one}", f"two windows are one task ({got})")
    if shot:
        key("KEY_F", "KEY_LEFTCTRL"), key("KEY_ESC")
        time.sleep(7)
        subprocess.run(["grim", shot], env=env)
    if state().get("selected") == f"t:app:{one}":
        key("KEY_F1")
        ok(until(lambda: not views(one), 5) and until(lambda: all(p.poll() is not None for p in first), 5), "F1 closes both of its windows, and it ends by itself")
        ok(other.poll() is None and len(views(two)) == 1, "the other program stays")
    subprocess.run([str(prog), "--toggle"], env=env)
    ok(until(lambda: state().get("visible") is False, 4) and panel.poll() is None, "--toggle puts it away, it goes on")
    subprocess.run([str(prog), "--quit"], env=env)
    ok(until(lambda: panel.poll() is not None, 5) and panel.returncode == 0, "--quit ends it")
finally:
    for p in reversed(procs):
        if p.poll() is None:
            p.terminate()
    for p in reversed(procs):
        try:
            p.wait(5)
        except subprocess.TimeoutExpired:
            p.kill()
print(f"{len(fails)} failed" if fails else "all right")
sys.exit(bool(fails))
