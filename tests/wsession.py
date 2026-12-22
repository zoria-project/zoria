"""A private Wayfire session for behaviour tests: a headless Wayfire of its own (no host, no real output), the preset's
generated wayfire.ini, and the shell with a state directory of its own.

    with session("RIO") as env: ...        # env: for qs ipc, grim, wtype, clients

Nothing here joins a running desktop: Wayfire runs on the headless backend and the display is the socket name it logs.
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

sys.path.insert(0, str(ROOT / "tests/shim"))


def ipc(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *args], env=env, capture_output=True, text=True).stdout.strip()


@contextlib.contextmanager
def session(preset, extra=None, native=None, outputs=1, ini_extra="", env_extra=None, plugins_extra=()):
    """`native`: the tokens name for the compositor file (default: the preset's own name). `outputs`: how many headless
    outputs Wayfire starts with (it cannot add one later); `ini_extra`: appended to the generated wayfire.ini, e.g. a scale.
    `env_extra`: more environment for the shell, e.g. the fixed applications of the screenshot tests (shots.fixed_apps)."""
    work = Path(tempfile.mkdtemp(prefix="zoria-wsess-"))
    run = wl.private_runtime()                           # the session's own runtime folder (see privatewl.private_runtime)
    procs = []
    try:
        base = {k: v for k, v in os.environ.items() if not k.startswith(("REVISH_", "ZAIAC_")) and k not in ("WAYLAND_DISPLAY", "DISPLAY", "HYPRLAND_INSTANCE_SIGNATURE", "WAYFIRE_SOCKET", "DBUS_SESSION_BUS_ADDRESS",
                                                                   "XDG_SESSION_ID")}      # Log Out on Wayfire ends $XDG_SESSION_ID: never the real one
        base.update(XDG_RUNTIME_DIR=str(run), ZORIA_TEST="1", LOCKET_TEST="1", ZORIA_TEST_QS_PIDFILE=str(work / "qs.pid"),
                    PATH=f"{wl.TEST_BIN}:{os.environ.get('PATH', os.defpath)}",
                    XDG_STATE_HOME=str(work / "state"), XDG_CACHE_HOME=str(work / "cache"), XDG_CONFIG_HOME=str(work / "config"), ZORIA_BASE_CONFIG_HOME=str(work / "config"), ZORIA_GRINDER_DIR=str(work / "grinder"), ZORIA_NOTES_DIR=str(work / "notes"), ZORIA_JOURNAL_DIR=str(work / "journal"), ZORIA_SSH_DIR=str(work / "ssh"), SSH_AUTH_SOCK=str(work / "no-agent.sock"), GNUPGHOME=str(work / "gnupg"),
                    ZORIA_COMPOSITOR="wayfire", XDG_CURRENT_DESKTOP="Wayfire:wlroots", QT_QPA_PLATFORM="wayland")
        wl.scrub(base)
        base.update(env_extra or {})
        if str(wl.TEST_BIN) not in base["PATH"].split(":"):      # a test's own PATH never brings the real hyprlock, ollama and xdg-open back
            base["PATH"] = f"{wl.TEST_BIN}:{base['PATH']}"
        bus = subprocess.Popen(["dbus-daemon", "--config-file", str(ROOT / "tests/dbus-quiet.conf"), "--nofork", "--print-address"], stdout=subprocess.PIPE, text=True)
        procs.append(bus)
        base["DBUS_SESSION_BUS_ADDRESS"] = bus.stdout.readline().strip()
        os.environ["ZORIA_BASE_CONFIG_HOME"] = str(work / "config")
        try:
            import apply
            apply.apply("wayfire", native or preset, out=str(work / "wayfire.ini"))
        finally:
            os.environ.pop("ZORIA_BASE_CONFIG_HOME", None)
        if plugins_extra:                        # e.g. stipc, Wayfire's own test plugin that moves and clicks the pointer
            ini = (work / "wayfire.ini").read_text()
            (work / "wayfire.ini").write_text(re.sub(r"^(plugins = .*)$", lambda m: m.group(1) + " " + " ".join(plugins_extra), ini, count=1, flags=re.M))
        # No key repeat: on a crowded machine a client hears of a key's release late and types the letter twice by itself.
        with open(work / "wayfire.ini", "a") as ini:
            ini.write("\n[input]\nkb_repeat_rate = 0\n" + (f"\n{ini_extra}\n" if ini_extra else ""))
        log = work / "wayfire.log"
        wf = subprocess.Popen(["wayfire", "-c", str(work / "wayfire.ini")],
                              env={**base, "WLR_BACKENDS": "headless", "WLR_LIBINPUT_NO_DEVICES": "1", "WLR_RENDERER": "gles2",
                                   "WLR_RENDER_DRM_DEVICE": wl.render_node(), "WLR_HEADLESS_OUTPUTS": str(outputs)},
                              stdout=open(log, "w"), stderr=subprocess.STDOUT)
        procs.append(wf)
        name, t0 = "", time.time()
        while time.time() - t0 < 20 and not name:
            m = re.search(r"Using socket name (\S+)", log.read_text(errors="replace"))
            name = m.group(1) if m else ""
            time.sleep(0.3)
        if not name or wl.real_display(run, name) or not (run / name).exists():
            raise RuntimeError(f"the private Wayfire gave no display of its own ({name!r}); refusing")
        time.sleep(1.5)
        env = {**base, "WAYLAND_DISPLAY": name, "WAYFIRE_SOCKET": str(run / f"wayfire-{name}-.socket")}
        first = subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=open(work / "qs.log", "w"), stderr=subprocess.STDOUT)
        time.sleep(4)
        first.send_signal(signal.SIGTERM)
        first.wait(10)
        sid = re.search(r'Shell ID: "([^"]+)"', re.sub(r"\x1b\[[0-9;]*m", "", (work / "qs.log").read_text())).group(1)
        state = work / "state/quickshell/by-shell" / sid
        state.mkdir(parents=True, exist_ok=True)
        values = bundle(preset)
        values["config.screensaverMinutes"] = 0          # a test session has no input: no screensaver over it
        values["config.presetName"] = preset
        values.update(extra or {})
        (state / "settings.json").write_text(json.dumps(values))
        shell = wl.own_shell(env, subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=open(work / "qs2.log", "w"), stderr=subprocess.STDOUT))
        procs.append(shell)
        (work / "qs.pid").write_text(str(shell.pid))
        t0 = time.time()
        while time.time() - t0 < 60 and not ipc(env, "inspect").startswith("{"):
            time.sleep(1)
        env["ZORIA_WORK"] = str(work)
        yield env
    finally:
        try:
            keep = ROOT / ".work/shots"
            keep.mkdir(parents=True, exist_ok=True)
            shutil.copy(work / "qs2.log", keep / "wsession.log")
            shutil.copy(work / "wayfire.log", keep / "wsession-wayfire.log")
        except OSError:
            pass
        for p in reversed(procs):
            p.terminate()
        for p in reversed(procs):
            try:
                p.wait(8)
            except subprocess.TimeoutExpired:
                p.kill()
        wl.sweep(work)
        shutil.rmtree(work, ignore_errors=True)
        shutil.rmtree(run, ignore_errors=True)
