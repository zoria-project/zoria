"""A private headless Hyprland + private session bus + the shell with a preset: for behaviour tests and shots."""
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
from shots import ROOT, bundle  # noqa: E402
import privatewl as wl  # noqa: E402


def wait_for_shell(env, timeout=90):
    """Until the shell answers over IPC and has its bar on screen (a slow machine must not look like a missing shell)."""
    t0 = time.time()
    while time.time() - t0 < timeout:
        r = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "inspect"], env=env, capture_output=True, text=True)
        layers = subprocess.run(["hyprctl", "layers"], env=env, capture_output=True, text=True).stdout
        if r.stdout.strip().startswith("{") and "namespace: dock" in layers:
            time.sleep(3)
            subprocess.run(["hyprctl", "dismissnotify", "-1"], env=env, capture_output=True)
            return True
        time.sleep(1.5)
    return False


def fix_monitor(env, size="1280x720", tries=30):
    """Pin the headless output to 1280x720 at scale 1 and wait until Hyprland says so. A keyword sent while Hyprland is
    still starting is dropped, and the output then stays at scale 2: every size in the picture doubles."""
    for _ in range(tries):
        wl.set_monitor(env, "HEADLESS-1", f"{size}@60")       # the virtual output (privatewl.stack disabled the window one)
        out = subprocess.run(["hyprctl", "monitors"], env=env, capture_output=True, text=True).stdout
        if f"{size}@" in out and re.search(r"scale:\s*1\b", out):
            return True
        time.sleep(1)
    return False


@contextlib.contextmanager
def session(preset, extra=None, env_extra=None, lua=False):
    """Yields env for subprocesses (qs ipc, grim, notify-send). `extra` overrides preset values.
    lua=True starts the private Hyprland from a hyprland.lua, where dispatchers are Lua expressions (the stock session)."""
    work = Path(tempfile.mkdtemp(prefix="revish-sess-"))
    run = Path(f"/run/user/{os.getuid()}")
    procs = []
    es = contextlib.ExitStack()
    try:
        (work / "h.conf").write_text("misc { disable_hyprland_logo = true }\ndebug { disable_logs = true }\nmonitor = , 1280x720@60, 0x0, 1\n")
        (work / "h.lua").write_text('hl.monitor({ output = "", mode = "1280x720@60", position = "0x0", scale = 1 })\n'
                                    'hl.config({ misc = { disable_hyprland_logo = true }, debug = { disable_logs = true } })\n')
        lua = lua or wl.LUA                                # 0.57 reads only Lua
        st = es.enter_context(wl.stack(work, work / ("h.lua" if lua else "h.conf")))   # a private host, Hyprland nested in it, a virtual output
        base = {k: v for k, v in st["env"].items() if k != "DBUS_SESSION_BUS_ADDRESS"}
        bus = subprocess.Popen(["dbus-daemon", "--config-file", str(ROOT / "tests/dbus-quiet.conf"), "--nofork", "--print-address"], stdout=subprocess.PIPE, text=True)
        procs.append(bus)
        env = {**base, "XDG_STATE_HOME": str(work / "state"), "XDG_CACHE_HOME": str(work / "cache"), "REVISH_GRINDER_DIR": str(work / "grinder"), "REVISH_NOTES_DIR": str(work / "notes"), "REVISH_JOURNAL_DIR": str(work / "journal"), "REVISH_SSH_DIR": str(work / "ssh"), "SSH_AUTH_SOCK": str(work / "no-agent.sock"), "GNUPGHOME": str(work / "gnupg"),
               "XDG_CONFIG_HOME": str(work / "config"), "REVISH_BASE_CONFIG_HOME": str(work / "config"), "REVISH_COMPOSITOR": "hyprland",
               "XDG_CURRENT_DESKTOP": "Hyprland", "QT_QPA_PLATFORM": "wayland", "DBUS_SESSION_BUS_ADDRESS": bus.stdout.readline().strip()}
        wl.scrub(env)
        env.update(env_extra or {})
        log = work / "qs.log"
        first = subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=open(log, "w"), stderr=subprocess.STDOUT)
        time.sleep(4)
        first.send_signal(signal.SIGTERM)
        first.wait(10)
        sid = re.search(r'Shell ID: "([0-9a-f]+)"', re.sub(r"\x1b\[[0-9;]*m", "", log.read_text())).group(1)
        state = work / "state/quickshell/by-shell" / sid
        state.mkdir(parents=True, exist_ok=True)
        values = bundle(preset)
        values["config.screensaverMinutes"] = 0          # a test session has no input: no screensaver over it
        values.update(extra or {})
        (state / "settings.json").write_text(json.dumps(values))
        procs.append(wl.own_shell(env, subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=open(work / "qs2.log", "w"), stderr=subprocess.STDOUT)))
        wait_for_shell(env)
        yield env
    finally:
        try:                                               # the shell's log, kept for the last run
            keep = ROOT / ".work/shots"
            keep.mkdir(parents=True, exist_ok=True)
            shutil.copy(work / "qs2.log", keep / "session.log")
        except OSError:
            pass
        for p in procs:
            p.terminate()
        for p in procs:
            try:
                p.wait(8)
            except subprocess.TimeoutExpired:
                p.kill()
        wl.sweep(work)
        es.close()
        shutil.rmtree(work, ignore_errors=True)
