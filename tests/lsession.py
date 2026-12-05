"""A private labwc session for behaviour tests and screenshots: a headless labwc of its own with a runtime directory of
its own (so its display is the only one there), the generated labwc configuration, and the shell with a state
directory of its own.

    with session("RIO") as env: ...        # env: for qs ipc, grim, wtype, clients, bin/revish-workspaces

Nothing here joins a running desktop. tests/labwc-smoke.py drives a labwc from the inside instead (-S); this one keeps
labwc idle and drives it from outside, like tests/hsession.py and tests/wsession.py.
"""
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

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from shots import ROOT, bundle  # noqa: E402


def ipc(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *args], env=env, capture_output=True, text=True).stdout.strip()


@contextlib.contextmanager
def session(preset, extra=None, renderer="pixman", env_extra=None, outputs=1):
    work = Path(tempfile.mkdtemp(prefix="revish-lsess-"))
    run = work / "runtime"
    run.mkdir(mode=0o700)
    procs = []
    try:
        base = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY", "HYPRLAND_INSTANCE_SIGNATURE", "WAYFIRE_SOCKET",
                                                                   "DBUS_SESSION_BUS_ADDRESS", "XDG_SESSION_ID", "LABWC_PID")}
        base.update(XDG_RUNTIME_DIR=str(run), REVISH_TEST="1", REVISH_TEST_QS_PIDFILE=str(work / "qs.pid"), PATH=f"{wl.TEST_BIN}:{os.environ.get('PATH', os.defpath)}",
                    XDG_STATE_HOME=str(work / "state"), XDG_CONFIG_HOME=str(work / "config"), XDG_CACHE_HOME=str(work / "cache"), REVISH_GRINDER_DIR=str(work / "grinder"), REVISH_NOTES_DIR=str(work / "notes"), REVISH_JOURNAL_DIR=str(work / "journal"), REVISH_SSH_DIR=str(work / "ssh"), SSH_AUTH_SOCK=str(work / "no-agent.sock"), GNUPGHOME=str(work / "gnupg"),
                    REVISH_BASE_CONFIG_HOME=str(work / "config"), REVISH_BASE_STATE_HOME=str(work / "state"),
                    REVISH_COMPOSITOR="labwc", REVISH_LABWC_CONFIG=str(work / "config/labwc"), XDG_CURRENT_DESKTOP="labwc",
                    QT_QPA_PLATFORM="wayland", TZ="UTC")
        wl.scrub(base)
        base.update(env_extra or {})
        bus = subprocess.Popen(["dbus-daemon", "--config-file", str(ROOT / "tests/dbus-quiet.conf"), "--nofork", "--print-address"], stdout=subprocess.PIPE, text=True)
        procs.append(bus)
        base["DBUS_SESSION_BUS_ADDRESS"] = bus.stdout.readline().strip()
        subprocess.run([str(ROOT / "bin/revish-helper"), "labwc", "set", "iconTheme", "breeze"], env=base, check=True)
        (work / "config/labwc/autostart").write_text("#!/bin/sh\n")
        log = work / "labwc.log"
        labwc = subprocess.Popen(["labwc", "-C", str(work / "config/labwc"), "-S", "sleep 100000"],
                                 env={**base, "WLR_BACKENDS": "headless", "WLR_HEADLESS_OUTPUTS": str(outputs), "WLR_LIBINPUT_NO_DEVICES": "1",
                                      "WLR_RENDERER": renderer, **({"WLR_RENDER_DRM_DEVICE": wl.render_node()} if renderer != "pixman" else {})},
                                 stdout=open(log, "w"), stderr=subprocess.STDOUT, start_new_session=True)
        procs.append(labwc)
        name, t0 = "", time.time()
        while time.time() - t0 < 20 and not name:
            found = sorted(p.name for p in run.glob("wayland-*") if not p.name.endswith(".lock"))
            name = found[0] if found else ""
            time.sleep(0.3)
        if not name:
            raise RuntimeError("the private labwc gave no display:\n" + log.read_text(errors="replace")[-2000:])
        time.sleep(1.0)
        env = {**base, "WAYLAND_DISPLAY": name, "LABWC_PID": str(labwc.pid)}
        layout = ["--output", "HEADLESS-1", "--custom-mode", "1280x720", "--pos", "0,0"]
        if outputs > 1:                          # the second to the right, at scale 1.5 (as tests/wmultimonitor.py); one call,
            layout += ["--output", "HEADLESS-2", "--custom-mode", "1280x720", "--pos", "1280,0", "--scale", "1.5"]   # or they overlap
        subprocess.run(["wlr-randr", *layout], env=env, capture_output=True)
        first = subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=open(work / "qs.log", "w"), stderr=subprocess.STDOUT)
        time.sleep(4)
        first.send_signal(signal.SIGTERM)
        first.wait(10)
        sid = re.search(r'Shell ID: "([0-9a-f]+)"', re.sub(r"\x1b\[[0-9;]*m", "", (work / "qs.log").read_text())).group(1)
        state = work / "state/quickshell/by-shell" / sid
        state.mkdir(parents=True, exist_ok=True)
        values = bundle(preset)
        values["config.screensaverMinutes"] = 0          # a test session has no input: no screensaver over it
        values["config.presetName"] = preset
        values.update(extra or {})
        (state / "settings.json").write_text(json.dumps(values))
        # every later `qs ipc` with this env reaches this shell only (tests/bin/qs), never the user's own
        shell = wl.own_shell(env, subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=open(work / "qs2.log", "w"), stderr=subprocess.STDOUT))
        procs.append(shell)
        (work / "qs.pid").write_text(str(shell.pid))
        t0 = time.time()
        while time.time() - t0 < 60 and not ipc(env, "inspect").startswith("{"):
            time.sleep(1)
        env["REVISH_WORK"] = str(work)
        yield env
    finally:
        try:
            keep = ROOT / ".work/shots"
            keep.mkdir(parents=True, exist_ok=True)
            shutil.copy(work / "qs2.log", keep / "lsession.log")
            shutil.copy(work / "labwc.log", keep / "lsession-labwc.log")
        except OSError:
            pass
        for p in reversed(procs):
            with contextlib.suppress(ProcessLookupError):
                p.terminate()
        for p in procs:
            if p.args and p.args[0] == "labwc":                # and the startup command it spawned
                with contextlib.suppress(ProcessLookupError, PermissionError):
                    os.killpg(p.pid, signal.SIGTERM)
        for p in reversed(procs):
            try:
                p.wait(8)
            except subprocess.TimeoutExpired:
                p.kill()
        wl.sweep(work)
        shutil.rmtree(work, ignore_errors=True)
