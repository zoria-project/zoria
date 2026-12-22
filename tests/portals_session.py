"""The keyring and the portals the way a ZORIA session sets them up (scripts/session-common.sh), in a private labwc
session (tests/lsession.py): its own D-Bus (no activation: every daemon here is started by the test), runtime directory,
home, PipeWire and keyring. Never the user's keyring, portals, PipeWire or systemd; zoria_publish and the SSH agent part
refuse inside a test, and that is checked too.

The keyring: started as SDDM's PAM does (`gnome-keyring-daemon --login`, the password on stdin), then the session's own
lines; the session must reuse that daemon, not start a second, and find the login keyring open.
The portals: the real xdg-desktop-portal with its gtk and wlr backends. First with only KDE's user-wide portals.conf
(default=kde) as it is on this machine: no screen sharing. Then with the file the session writes, after a restart (what
zoria_publish does): file dialogs from gtk, screenshots and screen sharing from wlr, secrets from gnome-keyring. A
screenshot through the portal, one frame of a screen cast through PipeWire, and a file dialog on the screen.

    python3 tests/portals_session.py [labwc|wayfire]     # shots in .work/shots/portals-*.png (portals-wayfire-*.png)

tests/wsession.py keeps Wayfire's socket in the real runtime directory: here every daemon gets one of the test's own
(the keyring's control socket and PipeWire's live there) and reaches Wayfire by the socket's full path.
"""
import contextlib
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import gi
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
import lsession  # noqa: E402
import wsession  # noqa: E402
from lsession import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"
PASSWORD = b"test-login-password"
KDE_FILE = "[preferred]\ndefault=kde\n"
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def ours(comm, run):
    """Processes named comm (as /proc shows it, 15 characters) whose runtime directory is this session's."""
    found = []
    for p in Path("/proc").iterdir():
        if not p.name.isdigit():
            continue
        try:
            if (p / "comm").read_text().strip() != comm[:15]:
                continue
            if f"XDG_RUNTIME_DIR={run}".encode() in (p / "environ").read_bytes().split(b"\0"):
                found.append(int(p.name))
        except OSError:
            pass
    return found


def backends(log):
    """Which backend xdg-desktop-portal took for each interface, from its --verbose log."""
    import re
    return {m.group(2): m.group(1) for m in re.finditer(r"Using (\S+)\.portal for org\.freedesktop\.impl\.portal\.(\w+)", log.read_text(errors="replace"))}


def pw_dump(env):
    import json
    try:
        return json.loads(subprocess.run(["pw-dump"], env=env, capture_output=True, text=True, timeout=10).stdout or "[]")
    except (ValueError, subprocess.TimeoutExpired):
        return []


class Bus:
    def __init__(self, address):
        self.c = Gio.DBusConnection.new_for_address_sync(
            address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
        self.sender = self.c.get_unique_name()[1:].replace(".", "_")
        self.n = 0

    def call(self, dest, path, iface, method, args=None, reply=None, timeout=10):
        return self.c.call_sync(dest, path, iface, method, args, GLib.VariantType(reply) if reply else None,
                                Gio.DBusCallFlags.NONE, timeout * 1000, None).unpack()

    def owner(self, name):
        try:
            return self.call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "GetConnectionUnixProcessID",
                             GLib.Variant("(s)", (name,)), "(u)")[0]
        except GLib.Error:
            return 0

    def wait_for(self, name, secs=20):
        t0 = time.time()
        while time.time() - t0 < secs and not self.owner(name):
            time.sleep(0.2)
        return self.owner(name)

    def interfaces(self, dest, path):
        xml = self.call(dest, path, "org.freedesktop.DBus.Introspectable", "Introspect", None, "(s)")[0]
        return {i.name for i in Gio.DBusNodeInfo.new_for_xml(xml).interfaces}

    def request(self, iface, method, make_args, secs=30):
        """A portal call that answers through a Request object's Response signal: (code, results), or None."""
        self.n += 1
        token = f"zoria{self.n}"
        path = f"/org/freedesktop/portal/desktop/request/{self.sender}/{token}"
        got = {}
        sid = self.c.signal_subscribe(None, "org.freedesktop.portal.Request", "Response", path, None, Gio.DBusSignalFlags.NONE,
                                      lambda *a: got.setdefault("r", a[5].unpack()))
        try:
            self.call("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", iface, method, make_args(token), timeout=secs)
            ctx, t0 = GLib.MainContext.default(), time.time()
            while "r" not in got and time.time() - t0 < secs:
                ctx.iteration(False)
                time.sleep(0.02)
        finally:
            self.c.signal_unsubscribe(sid)
        return got.get("r")


def opts(token, **kw):
    v = {"handle_token": GLib.Variant("s", token)}
    for k, x in kw.items():
        v[k] = x
    return v


def png_size(path):
    with open(path, "rb") as f:
        head = f.read(24)
    return (int.from_bytes(head[16:20], "big"), int.from_bytes(head[20:24], "big")) if head[:8] == b"\x89PNG\r\n\x1a\n" else None


def main(desktop="wayfire"):
    SHOTS.mkdir(parents=True, exist_ok=True)
    tag = "" if desktop == "labwc" else desktop + "-"
    with (lsession if desktop == "labwc" else wsession).session("STANDARD") as env:
        work = Path(env["ZORIA_WORK"]) / "portals"
        home, conf, data, run = work / "home", work / "config", work / "data", work / "runtime"
        for d in (home, conf / "xdg-desktop-portal", data):
            d.mkdir(parents=True)
        run.mkdir(mode=0o700)
        run = str(run)
        if run.startswith(f"/run/user/{os.getuid()}") or not run.startswith(tempfile.gettempdir()):
            raise SystemExit("portals_session: the runtime directory is not the test's own; refusing")
        (conf / "xdg-desktop-portal/portals.conf").write_text(KDE_FILE)        # as the user's KDE left it
        penv = {**env, "HOME": str(home), "XDG_CONFIG_HOME": str(conf), "XDG_DATA_HOME": str(data), "ZORIA_BASE_CONFIG_HOME": str(conf),
                "XDG_RUNTIME_DIR": run, "WAYLAND_DISPLAY": str(Path(env["XDG_RUNTIME_DIR"], env["WAYLAND_DISPLAY"])),
                "ZORIA_PORTAL_FILE": str(work / "none.portal"),            # without ZORIA's own (tests/portal_screens.py, test_portal.py), installed here or not
                "GSETTINGS_BACKEND": "memory", "GDK_BACKEND": "wayland", "NO_AT_BRIDGE": "1"}
        penv.pop("SSH_AUTH_SOCK", None)
        lsession.wl.scrub(penv)                                           # never the real keyring's control socket
        import json
        try:
            screen = tuple(json.loads(subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "inspect"], env=env,
                                                     capture_output=True, text=True).stdout).get("screen", []))
        except ValueError:
            screen = ()
        print(f"      {desktop}: XDG_CURRENT_DESKTOP={penv['XDG_CURRENT_DESKTOP']}, screen {screen}", flush=True)
        bus = Bus(env["DBUS_SESSION_BUS_ADDRESS"])
        procs, logs = [], {}

        def start(name, argv, stdin=None, extra=None):
            logs[name] = work / f"{name}.log"
            p = subprocess.Popen(argv, env={**penv, **(extra or {})}, stdin=subprocess.PIPE if stdin else subprocess.DEVNULL,
                                 stdout=open(logs[name], "w"), stderr=subprocess.STDOUT, start_new_session=True)
            if stdin:
                p.stdin.write(stdin)
                p.stdin.close()
            procs.append(p)
            return p

        def shot(name):
            path = SHOTS / f"portals-{tag}{name}.png"
            subprocess.run(["grim", str(path)], env=env, check=True)
            return path

        portal = None
        try:
            # ------------------------------------------------------------------------------------ the keyring
            pam = start("keyring", ["gnome-keyring-daemon", "--foreground", "--login"], stdin=PASSWORD)   # pam_gnome_keyring's auth step
            t0 = time.time()
            while time.time() - t0 < 10 and not Path(run, "keyring/control").exists():
                time.sleep(0.2)
            r = subprocess.run(["sh", "-c", '. "$1/scripts/session-common.sh"; zoria_keyring; zoria_ssh_agent; zoria_portals "$2"; '
                                'echo "control=${GNOME_KEYRING_CONTROL:-}"; echo "ssh=${SSH_AUTH_SOCK:-}"; '
                                'zoria_publish WAYLAND_DISPLAY; echo "publish=$?"', "sh", str(ROOT), desktop],
                               env=penv, capture_output=True, text=True, timeout=30)
            out = dict(line.split("=", 1) for line in r.stdout.splitlines() if "=" in line)
            check(r.returncode == 0 and out.get("control") in ("", f"{run}/keyring"),
                  f"the session's --start talks to the daemon PAM started (GNOME_KEYRING_CONTROL {out.get('control')!r})")
            check(ours("gnome-keyring-daemon", run) == [pam.pid], f"and starts no second one ({ours('gnome-keyring-daemon', run)}, PAM's {pam.pid})")
            check(bus.wait_for("org.freedesktop.secrets", 10) == pam.pid, "org.freedesktop.secrets is that daemon (the secrets component turned on)")
            try:
                locked = bus.call("org.freedesktop.secrets", "/org/freedesktop/secrets/collection/login", "org.freedesktop.DBus.Properties", "Get",
                                  GLib.Variant("(ss)", ("org.freedesktop.Secret.Collection", "Locked")), "(v)")[0]
            except GLib.Error as e:
                locked = str(e)
            check(locked is False, f"the login keyring is open, as after SDDM's login ({locked})")
            subprocess.run(["secret-tool", "store", "--label=zoria portal test", "zoria-test", "portals"], input="s3cret-for-the-test",
                           env=penv, text=True, capture_output=True, timeout=15)
            back = subprocess.run(["secret-tool", "lookup", "zoria-test", "portals"], env=penv, text=True, capture_output=True, timeout=15).stdout
            check(back == "s3cret-for-the-test", "a secret stored and read back through the Secret Service (secret-tool)")
            check(out.get("publish") == "1" and "refusing" in r.stderr, "zoria_publish refuses inside a test (the user-wide systemd stays untouched)")
            check(out.get("ssh") == "", "the SSH agent part does nothing inside a test")

            # ------------------------------------------------------------------------------------ the portal files
            written = conf / f"xdg-desktop-portal/{desktop}-portals.conf"
            want = ("[preferred]\ndefault=gtk\norg.freedesktop.impl.portal.ScreenCast=wlr\norg.freedesktop.impl.portal.Screenshot=wlr\n"
                    "org.freedesktop.impl.portal.Secret=gnome-keyring\n")
            plain = lambda f: "".join(ln for ln in f.read_text().splitlines(True) if not ln.startswith("# ZORIA's portals"))
            check(written.exists() and plain(written) == want, f"zoria_portals wrote {written.name}: gtk, wlr for the screen, gnome-keyring")
            if desktop == "wayfire":
                also = conf / "xdg-desktop-portal/wlroots-portals.conf"
                check(also.exists() and plain(also) == want, "and wlroots-portals.conf (Wayfire's own XDG_CURRENT_DESKTOP ends in wlroots)")
            check((conf / "xdg-desktop-portal/portals.conf").read_text() == KDE_FILE, "KDE's portals.conf is left as it was")
            if desktop == "labwc":
                helper = (ROOT / "tools/helper/labwc.cpp").read_text()
                check(want.replace("\n", "\\n") in helper, "the helper's labwc install writes the same file (tools/helper/labwc.cpp)")
            mine = "[preferred]\ndefault=gtk\n# mine\n"
            written.write_text(mine)
            subprocess.run(["sh", "-c", '. "$1/scripts/session-common.sh"; zoria_portals "$2"', "sh", str(ROOT), desktop], env=penv, check=True)
            check(written.read_text() == mine, "a desktop file the user changed is never replaced")
            for f in (conf / "xdg-desktop-portal").glob("*-portals.conf"):
                f.unlink()                               # the test's own files: the portal first runs with KDE's alone

            # ------------------------------------------------------------------------------------ the backends
            start("permission-store", ["/usr/lib/xdg-permission-store", "--replace"])
            start("gtk", ["/usr/lib/xdg-desktop-portal-gtk", "--replace", "--verbose"])
            xdpw_conf = work / "xdpw.conf"
            xdpw_conf.write_text("[screencast]\nchooser_type=none\n")      # the test's: no slurp to click, its one output   # the test's: no slurp to click
            pw = start("pipewire", ["pipewire"])
            t0 = time.time()
            while time.time() - t0 < 10 and not Path(run, "pipewire-0").exists():
                time.sleep(0.2)
            check(Path(run, "pipewire-0").exists() and pw.poll() is None, "a PipeWire of the test's own (its runtime directory, no session manager)")
            start("wlr", ["/usr/lib/xdg-desktop-portal-wlr", "--replace", "-l", "DEBUG", "-c", str(xdpw_conf)])
            for name in ("org.freedesktop.impl.portal.PermissionStore", "org.freedesktop.impl.portal.desktop.gtk", "org.freedesktop.impl.portal.desktop.wlr"):
                check(bus.wait_for(name) != 0, f"{name} is up")

            def portal_up(tag):
                p = start(f"portal-{tag}", ["/usr/lib/xdg-desktop-portal", "--replace", "--verbose"])
                bus.wait_for("org.freedesktop.portal.Desktop")
                time.sleep(1.0)
                return p, bus.interfaces("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop"), logs[f"portal-{tag}"]

            def stop(p):
                p.send_signal(signal.SIGTERM)
                with contextlib.suppress(subprocess.TimeoutExpired):
                    p.wait(5)
                t0 = time.time()
                while time.time() - t0 < 5 and bus.owner("org.freedesktop.portal.Desktop"):
                    time.sleep(0.1)

            # first with KDE's file only: what a portal left over from KDE (or started before the session's file) sees
            portal, ifaces, log = portal_up("kde")
            chosen = backends(log)
            check(chosen.get("ScreenCast") == "kde" and chosen.get("FileChooser") == "kde",
                  f"with KDE's portals.conf alone, KDE's backends answer here too: no screen sharing on {desktop} "
                  f"(ScreenCast {chosen.get('ScreenCast')}, FileChooser {chosen.get('FileChooser')})")
            stop(portal)
            # the session's file, and the portal restarted (zoria_publish's try-restart)
            subprocess.run(["sh", "-c", '. "$1/scripts/session-common.sh"; zoria_portals "$2"', "sh", str(ROOT), desktop], env=penv, check=True)
            portal, ifaces, log = portal_up(desktop)
            for i in ("FileChooser", "Screenshot", "ScreenCast", "Secret"):
                check(f"org.freedesktop.portal.{i}" in ifaces, f"with the session's file: org.freedesktop.portal.{i}")
            chosen = backends(log)
            for impl, backend in (("FileChooser", "gtk"), ("ScreenCast", "wlr"), ("Screenshot", "wlr"), ("Secret", "gnome-keyring")):
                check(chosen.get(impl) == backend, f"{impl} from {backend} ({chosen.get(impl)})")

            # ------------------------------------------------------------------------------------ the portals at work
            r = bus.request("org.freedesktop.portal.Screenshot", "Screenshot",
                            lambda t: GLib.Variant("(sa{sv})", ("", opts(t, interactive=GLib.Variant("b", False)))))
            uri = (r or (None, {}))[1].get("uri", "")
            got = Path(uri[7:]) if uri.startswith("file://") else None
            size = png_size(got) if got and got.exists() else None
            if got and got.exists():                     # xdpw's grim writes it to one fixed place (/tmp/out.png): moved out
                shutil.move(got, SHOTS / f"portals-{tag}screenshot.png")
            check(r is not None and r[0] == 0 and size == screen, f"a screenshot through the portal, the whole output ({r and r[0]}, {size})")

            r = bus.request("org.freedesktop.portal.ScreenCast", "CreateSession",
                            lambda t: GLib.Variant("(a{sv})", (opts(t, session_handle_token=GLib.Variant("s", "zoriacast")),)))
            sess = str((r or (None, {}))[1].get("session_handle", ""))
            check(r is not None and r[0] == 0 and sess != "", f"a screen cast session ({sess})")
            node = None
            if sess:
                r = bus.request("org.freedesktop.portal.ScreenCast", "SelectSources",
                                lambda t: GLib.Variant("(oa{sv})", (sess, opts(t, types=GLib.Variant("u", 1), multiple=GLib.Variant("b", False)))))
                check(r is not None and r[0] == 0, "a monitor chosen (the test's xdpw takes the one output without asking)")
                r = bus.request("org.freedesktop.portal.ScreenCast", "Start", lambda t: GLib.Variant("(osa{sv})", (sess, "", opts(t))))
                streams = (r or (None, {}))[1].get("streams", [])
                node = streams[0][0] if streams else None
                check(r is not None and r[0] == 0 and node is not None, f"the cast started: PipeWire node {node} ({streams and streams[0][1]})")
            if node is not None:
                frame = work / "cast.png"
                dump = pw_dump(penv)
                cast = next((o["info"]["props"] for o in dump if o.get("id") == node), {})
                gst = start("gst", ["gst-launch-1.0", "-q", "pipewiresrc", f"target-object={cast.get('object.serial', node)}", "num-buffers=1",
                                    "!", "videoconvert", "!", "pngenc", "!", "filesink", f"location={frame}"])
                # no session manager here (it would start ALSA): the test links the cast's port to gst's itself, once gst is
                # connected (its plugins take a few seconds to load)
                pw = lambda *a: subprocess.run(["pw-link", *a], env=penv, capture_output=True, text=True, timeout=10).stdout.split("\n")
                outs = [ln.strip() for ln in pw("-o") if ln.strip().startswith(str(cast.get("node.name", "?")) + ":")]
                ins, t0 = [], time.time()
                while time.time() - t0 < 20 and not ins and gst.poll() is None:
                    time.sleep(0.5)
                    ins = [ln.strip() for ln in pw("-i") if ln.strip()]
                if outs and ins:
                    pw(outs[0], ins[0])
                print(f"      linked {outs[:1]} -> {ins[:1]}", flush=True)
                with contextlib.suppress(subprocess.TimeoutExpired):
                    gst.wait(15)
                if frame.exists() and frame.stat().st_size:
                    shutil.copy(frame, SHOTS / f"portals-{tag}screencast.png")
                check(frame.exists() and png_size(frame) == screen, f"one frame of the cast through PipeWire, the whole output ({frame.exists() and png_size(frame)})")
                bus.call("org.freedesktop.portal.Desktop", sess, "org.freedesktop.portal.Session", "Close")

            def windows():
                import json
                out = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "inspect"], env=env, capture_output=True, text=True).stdout
                try:
                    return json.loads(out).get("windows", -1)
                except ValueError:
                    return -1
            before = windows()
            handle = bus.call("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.FileChooser", "OpenFile",
                              GLib.Variant("(ssa{sv})", ("", "Open a file for the test", opts("zoriaopen"))), "(o)")[0]
            t0 = time.time()
            while time.time() - t0 < 15 and windows() <= before:
                time.sleep(0.5)
            time.sleep(1.5)
            shot("filechooser")
            check(windows() == before + 1, f"a file dialog opens on this desktop ({before} → {windows()} windows; portals-{tag}filechooser.png)")
            bus.call("org.freedesktop.portal.Desktop", handle, "org.freedesktop.portal.Request", "Close")
            t0 = time.time()
            while time.time() - t0 < 10 and windows() > before:
                time.sleep(0.5)
            check(windows() == before, "and closes when the request is closed")
        finally:
            for p in reversed(procs):
                with contextlib.suppress(ProcessLookupError):
                    p.send_signal(signal.SIGTERM)
            for p in procs:
                with contextlib.suppress(subprocess.TimeoutExpired):
                    p.wait(5)
                if p.poll() is None:
                    p.kill()
            for comm in ("gnome-keyring-daemon", "xdg-desktop-portal", "xdg-desktop-portal-gtk", "xdg-desktop-portal-wlr", "xdg-permission-store", "pipewire"):
                for pid in ours(comm, run):
                    with contextlib.suppress(ProcessLookupError):
                        os.kill(pid, signal.SIGKILL)
            for name, path in logs.items():
                with contextlib.suppress(OSError):
                    shutil.copy(path, SHOTS / f"portals-{tag}{name}.log")
    print("portals: all good" if not failures else f"portals: {len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:2]))
