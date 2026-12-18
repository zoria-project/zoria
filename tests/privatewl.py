"""Which Wayland socket belongs to the compositor a test started: the one that appeared after it, never one that was there before.

A fixed name such as wayland-1 is a guess about which socket the test's own Hyprland receives. After a reboot, or when
another desktop owns that name, the guess points at the user's real session, and a shell started with it would draw on
the real screen. Every test that starts clients (the shell, grim, wtype) takes its display from here and refuses to go on
without one.
"""
import os
import subprocess
import tempfile
import time
from pathlib import Path


def build_helper():
    """The shell's resident helper (bin/zoria-helper, tools/helper) as the session start builds it: a test session must
    not run an older one than its sources."""
    root = Path(__file__).resolve().parents[1]
    subprocess.run(["sh", str(root / "scripts/build-helper.sh"), "--if-stale"], check=True)


build_helper()


def wayfire_call(env, method, data=None):
    """One Wayfire IPC call through the shell's helper (bin/zoria-helper wf), as the session sees it."""
    import json
    root = Path(__file__).resolve().parents[1]
    r = subprocess.run([str(root / "bin/zoria-helper"), "wf", method] + ([json.dumps(data)] if data is not None else []),
                       env=env, capture_output=True, text=True)
    try:
        return json.loads(r.stdout)
    except ValueError:
        return None


def sockets(run):
    return {p.name for p in Path(run).glob("wayland-*") if not p.name.endswith(".lock")}


def private_runtime():
    """A runtime folder of the session's own (0700): what the shell and its tests leave there (safe mode's marker, the
    lock's, zoriafs, the windows' numbers) never reaches the real /run/user, nor a sound the real card. Short, under
    /tmp: a Unix socket's path has room for 108 bytes, and Hyprland's lies under hypr/<a 60-character signature>/."""
    return Path(tempfile.mkdtemp(prefix="zr", dir="/tmp"))


def real_display(run, name):
    """Whether `name` in the runtime folder `run` is the real session's display: only when both are the real ones (each
    private session has a runtime folder of its own, where wayland-1 is just its own first socket)."""
    real = os.environ.get("XDG_RUNTIME_DIR") or f"/run/user/{os.getuid()}"
    return Path(run).resolve() == Path(real).resolve() and name == os.environ.get("WAYLAND_DISPLAY")


def wait_new_socket(run, before, started, timeout=40):
    """The socket created after `started` (time.time() taken before the compositor was launched) that was not in `before`."""
    t0 = time.time()
    while time.time() - t0 < timeout:
        fresh = [n for n in sockets(run) - set(before) if (Path(run) / n).stat().st_mtime >= started - 1]
        if len(fresh) == 1:
            if real_display(run, fresh[0]):
                raise RuntimeError(f"{fresh[0]} is the real session's display; refusing")
            return fresh[0]
        time.sleep(0.5)
    raise RuntimeError("the private compositor created no new Wayland socket; refusing to start clients "
                       f"(pre-existing sockets: {sorted(before)}, real display: {os.environ.get('WAYLAND_DISPLAY')!r})")


# ---------------------------------------------------------------------------------------------------------------------
# The private stack. Hyprland 0.56 has no headless-only switch (the old AQ_BACKENDS / HYPRLAND_HEADLESS_ONLY variables do
# nothing): it starts on a Wayland host or on DRM and does not start at all without one. Left alone it joined whatever
# Wayland session it found, which made earlier "headless" runs windows inside the user's real desktop. So the stack brings
# its own host: a headless Wayfire (wlroots, no real output) on a socket of its own, then Hyprland nested in that host, then
# a virtual HEADLESS output. Nothing here ever takes the real session's display.
import contextlib
import subprocess

HOST_INI = '[core]\nplugins = place window-rules\nvwidth = 1\nvheight = 1\n\n[window-rules]\nmax = on created if type is "toplevel" then maximize\n'


def render_node():
    """A render node that is not NVIDIA's: the host's dmabuf device must be one that Hyprland's allocator can use."""
    override = os.environ.get("ZORIA_TEST_RENDER_NODE")
    if override:
        return override
    nodes = sorted(Path("/dev/dri").glob("renderD*"))
    for node in nodes:
        vendor = Path(f"/sys/class/drm/{node.name}/device/vendor")
        if vendor.is_file() and vendor.read_text().strip() != "0x10de":
            return str(node)
    return str(nodes[0]) if nodes else ""


TEST_BIN = Path(__file__).resolve().parent / "bin"
sys_path_adapters = str(Path(__file__).resolve().parents[1] / "tests/shim")      # the adapters, through bin/zoria-helper


def lua_only():
    """Hyprland 0.57 reads only Lua configs and has no `hyprctl keyword`: the tests then write Lua and use `hyprctl eval`."""
    import sys
    if sys_path_adapters not in sys.path:
        sys.path.insert(0, sys_path_adapters)
    import hyprland
    return hyprland.lua_only()


LUA = lua_only()


def set_monitor(env, output, mode, position="0x0", scale=1):
    """One Hyprland output: `hyprctl keyword monitor` up to 0.56, `hyprctl eval 'hl.monitor(...)'` from 0.57."""
    if LUA:
        return _hyprctl(env, "eval", f'hl.monitor({{ output = "{output}", mode = "{mode}", position = "{position}", scale = {scale} }})')
    return _hyprctl(env, "keyword", "monitor", f"{output},{mode},{position},{scale}")


def preset_config(work, preset):
    """The private Hyprland's config with one preset's generated frame and keys (no autostart), in the language it reads."""
    import json
    import sys
    if sys_path_adapters not in sys.path:
        sys.path.insert(0, sys_path_adapters)
    from apply import apply, with_options, ROOT
    from tokens import tokens
    work = Path(work)
    if LUA:
        import hyprland
        gen = work / f"{preset}.lua"
        gen.write_text(hyprland.render_lua(with_options(tokens(preset), "hyprland"), None, ROOT, autostart=False)[0])
        return base_config(work, lua_extra=f"dofile({json.dumps(str(gen))})\n")
    gen = work / f"{preset}.conf"
    apply("hyprland", preset, out=str(gen))
    return base_config(work, hyprlang_extra=f"source = {gen}\n")


def dispatch(env, lua, *classic):
    """A dispatcher in the form the private Hyprland takes: the Lua expression on 0.57 (and in a hyprland.lua), the classic
    name and arguments otherwise."""
    return _hyprctl(env, "dispatch", lua) if LUA else _hyprctl(env, "dispatch", *classic)


def move_cursor(env, x, y):
    return dispatch(env, f"hl.dsp.cursor.move({{ x = {x}, y = {y} }})", "movecursor", str(x), str(y))


def disable_monitor(env, output):
    if LUA:
        return _hyprctl(env, "eval", f'hl.monitor({{ output = "{output}", disabled = true }})')
    return _hyprctl(env, "keyword", "monitor", f"{output},disable")


def base_config(work, size="1280x720", hyprlang_extra="", lua_extra=""):
    """A private Hyprland's config in the language it reads: no logo, no logs, every output at `size` and scale 1.
    Returns its path."""
    work = Path(work)
    if LUA:
        path = work / "h.lua"
        path.write_text(f'hl.monitor({{ output = "", mode = "{size}@60", position = "0x0", scale = 1 }})\n'
                        "hl.config({ misc = { disable_hyprland_logo = true, disable_splash_rendering = true }, debug = { disable_logs = true } })\n"
                        + lua_extra)
    else:
        path = work / "h.conf"
        path.write_text("misc { disable_hyprland_logo = true\n disable_splash_rendering = true }\ndebug { disable_logs = true }\n"
                        f"monitor = , {size}@60, 0x0, 1\n" + hyprlang_extra)
    return path


def sweep(work):
    """What a private session leaves behind once its shell and compositor are gone: what the shell started (`nmcli
    monitor` waits for a network change that never comes in a test, and outlived its shell by the hundred, 3.7 GB on
    2026-12-05) and the compositor's startup command. Found by the session's own state directory in their environment,
    which nothing outside that session has."""
    import signal
    mark = f"XDG_STATE_HOME={Path(work) / 'state'}".encode()
    for proc in Path("/proc").iterdir():
        if not proc.name.isdigit() or int(proc.name) == os.getpid():
            continue
        try:
            if mark in (proc / "environ").read_bytes().split(b"\0"):
                os.kill(int(proc.name), signal.SIGKILL)
        except OSError:
            pass
    # and what it mounted: the shell's desktop file system (zoriafs, FUSE) under the session's runtime folder. Its
    # process is gone by now, but the mount point stays in the kernel's table, dead, until it is taken out: fifteen of
    # them were found on 2026-12-10, one a session.
    import shutil
    import subprocess
    under = str(Path(work)) + "/"
    try:
        points = [line.split()[1].replace("\\040", " ") for line in Path("/proc/self/mounts").read_text().splitlines() if len(line.split()) > 2]
    except OSError:
        points = []
    for point in points:
        if not point.startswith(under):
            continue
        for tool in ("fusermount3", "fusermount"):
            if shutil.which(tool) and subprocess.run([tool, "-uz", point], capture_output=True).returncode == 0:
                break


def own_shell(env, proc):
    """Pins every later `qs ... ipc` made with `env` to the test's shell `proc` (tests/bin/qs adds --pid). Quickshell's
    IPC otherwise picks the newest instance of this config, which is the user's own shell whenever the test's is down."""
    env["ZORIA_TEST_QS_PID"] = str(proc.pid)
    if not env.get("PATH", "").startswith(str(TEST_BIN) + ":"):
        env["PATH"] = f"{TEST_BIN}:{env.get('PATH', os.defpath)}"
    return proc


def dismiss_notices(env):
    """Hyprland's own on-screen warnings (config format, started without start-hyprland) would sit on top of a screenshot."""
    _hyprctl(env, "dismissnotify", "-1")


def _hyprctl(env, *args):
    return subprocess.run(["hyprctl", *args], env=env, capture_output=True, text=True).stdout


@contextlib.contextmanager
def stack(work, conf, size="1280x720"):
    """Yields {"env", "display", "sig", "host"}: a clean environment whose WAYLAND_DISPLAY is the private Hyprland's own socket.

    `conf` is the Hyprland config the caller wrote; the stack only adds the virtual output.
    """
    work = Path(work)
    run = private_runtime()                           # the session's own runtime folder (see privatewl.private_runtime)
    base = {k: v for k, v in os.environ.items() if not k.startswith(("REVISH_", "ZAIAC_")) and k not in INHERITED and k not in ("WAYLAND_DISPLAY", "DISPLAY", "HYPRLAND_INSTANCE_SIGNATURE", "WAYFIRE_SOCKET", "XDG_SESSION_ID")}
    base["XDG_RUNTIME_DIR"] = str(run)
    base["ZORIA_TEST"] = "1"                 # scripts/session.sh refuses to run under this
    base["PATH"] = f"{TEST_BIN}:{base.get('PATH', os.defpath)}"   # tests/bin/qs: ipc refused until own_shell() names the pid
    (work / "host.ini").write_text(HOST_INI)
    procs = []
    try:
        socks, started = sockets(run), time.time()
        host = subprocess.Popen(["wayfire", "-c", str(work / "host.ini"), "-d"],
                                env={**base, "WLR_BACKENDS": "headless", "WLR_LIBINPUT_NO_DEVICES": "1", "WLR_RENDERER": "gles2",
                                     "WLR_RENDER_DRM_DEVICE": render_node()},
                                stdout=open(work / "host.log", "w"), stderr=subprocess.STDOUT)
        procs.append(host)
        host_display = wait_new_socket(run, socks, started)
        hypr_before = set(os.listdir(run / "hypr")) if (run / "hypr").exists() else set()
        socks, started = sockets(run), time.time()
        hl = subprocess.Popen(["Hyprland", "-c", str(conf)], env={**base, "WAYLAND_DISPLAY": host_display, "XDG_CURRENT_DESKTOP": "Hyprland"},
                              stdout=open(work / "hyprland.out", "w"), stderr=subprocess.STDOUT)
        procs.append(hl)
        display = wait_new_socket(run, socks, started)
        t0 = time.time()
        sig = ""
        while time.time() - t0 < 20 and not sig:
            fresh = set(os.listdir(run / "hypr")) - hypr_before if (run / "hypr").exists() else set()
            sig = max(fresh, key=lambda d: (run / "hypr" / d).stat().st_mtime) if fresh else ""
            time.sleep(0.3)
        if not sig:
            raise RuntimeError("the private Hyprland left no instance directory")
        env = {**base, "HYPRLAND_INSTANCE_SIGNATURE": sig, "WAYLAND_DISPLAY": display}
        if display == host_display or real_display(run, display):
            raise RuntimeError("the private stack resolved to a display that is not its own; refusing")
        _hyprctl(env, "output", "create", "headless")
        t0, ready = time.time(), False
        while time.time() - t0 < 20 and not ready:
            set_monitor(env, "HEADLESS-1", f"{size}@60")
            out = _hyprctl(env, "monitors")
            ready = f"{size}@" in out and "HEADLESS-1" in out and bool(__import__("re").search(r"scale:\s*1\b", out))
            time.sleep(0.5)
        if not ready:
            raise RuntimeError(f"the virtual output did not come up at {size}")
        # the nested window's own output (WAYLAND-n) would lie under the virtual one at 0x0 and get every surface twice
        for name in __import__("re").findall(r"^Monitor (WAYLAND-\d+)", _hyprctl(env, "monitors"), __import__("re").M):
            disable_monitor(env, name)
            with open(conf, "a") as f:                     # and after every reload (the shell reloads Hyprland's config)
                f.write(f'hl.monitor({{ output = "{name}", disabled = true }})\n' if LUA else f"monitor = {name}, disable\n")
        dispatch(env, "hl.dsp.focus({ workspace = 1 })", "workspace", "1")      # the virtual output came up on workspace 2
        time.sleep(1)
        dismiss_notices(env)
        yield {"env": env, "display": display, "sig": sig, "host": host_display}
    finally:
        for p in reversed(procs):
            p.terminate()
        for p in reversed(procs):
            try:
                p.wait(8)
            except subprocess.TimeoutExpired:
                p.kill()
        __import__("shutil").rmtree(run, ignore_errors=True)       # the session's own runtime folder, Hyprland's instance in it


# What a test session must never inherit from the session the tests are started in: the real keyring's control socket
# (gnome-keyring-daemon --start would talk to the user's own daemon through it), the real agents and the real desktop's
# name. Found 2026-12-05: after a login to a ZORIA session, GNOME_KEYRING_CONTROL was in the environment and
# tests/portals_session.py reached the real daemon.
INHERITED = ("GNOME_KEYRING_CONTROL", "GNOME_KEYRING_PID", "GPG_AGENT_INFO", "SSH_AGENT_PID", "KDE_FULL_SESSION", "KDE_SESSION_VERSION", "DESKTOP_SESSION")


def scrub(env):
    for name in INHERITED:
        env.pop(name, None)
    return env
