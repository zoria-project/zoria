#!/usr/bin/env python3
"""An app asking the system for the screen, all the way: the real xdg-desktop-portal, xdg-desktop-portal-wlr and
PipeWire on a private bus in a private headless Wayfire, ZORIA's portal between them. A screen is shared only after the
window said yes, for the app it names; refused, closed or given up on, nothing is shared. A picture is pointed at on the
desktop. INDEX's window opens on the private display and is driven by stipc's keys.

    python3 tests/portal_screens.py
"""
import contextlib
import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gi.repository import GLib  # noqa: E402
from portals_session import Bus, opts, png_size  # noqa: E402
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402
import privatewl  # noqa: E402

HELPER = str(ROOT / "bin/zoria-helper")


def main():
    fails, procs = [], []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    shots = ROOT / ".work/shots"
    shots.mkdir(parents=True, exist_ok=True)
    with session("STANDARD", extra={"config.crtEffects": False}, plugins_extra=("stipc",), outputs=2) as env:
        work = Path(env["ZORIA_WORK"]) / "screens"
        home, conf, data = work / "home", work / "config", work / "data"
        for d in (home, conf, data / "xdg-desktop-portal/portals"):
            d.mkdir(parents=True)
        source = (ROOT / "integrations/portal/zoria.portal").read_text()
        (data / "xdg-desktop-portal/portals/zoria.portal").write_text(source)
        for f in ("gtk", "wlr"):
            (data / f"xdg-desktop-portal/portals/{f}.portal").write_text(Path(f"/usr/share/xdg-desktop-portal/portals/{f}.portal").read_text())
        penv = {**env, "XDG_CURRENT_DESKTOP": "wayfire", "HOME": str(home), "XDG_CONFIG_HOME": str(conf), "ZORIA_BASE_CONFIG_HOME": str(conf), "XDG_DATA_HOME": str(data), "XDG_CACHE_HOME": str(work / "cache"),
                "ZORIA_PORTAL_FILE": str(data / "xdg-desktop-portal/portals/zoria.portal"), "ZORIA_PORTAL_PROGRAM": str(ROOT / "bin/zoria-portal"),
                "XDG_DESKTOP_PORTAL_DIR": str(data / "xdg-desktop-portal/portals"), "GSETTINGS_BACKEND": "memory", "GDK_BACKEND": "wayland", "NO_AT_BRIDGE": "1"}
        privatewl.scrub(penv)
        bus = Bus(env["DBUS_SESSION_BUS_ADDRESS"])

        def start(name, *argv):
            p = subprocess.Popen(argv, env=penv, stdin=subprocess.DEVNULL, stdout=open(work / f"{name}.log", "w"), stderr=subprocess.STDOUT, start_new_session=True)
            procs.append(p)
            return p

        def wf(method, data=None):
            return json.loads(subprocess.run([HELPER, "wf", method, json.dumps(data or {})], env=env, capture_output=True, text=True).stdout or "{}")

        def key(name):
            for down in (True, False):
                wf("stipc/feed_key", {"key": name, "state": down})
            time.sleep(0.2)

        def until(test, secs=8):
            t0 = time.time()
            while time.time() - t0 < secs:
                if test():
                    return True
                GLib.MainContext.default().iteration(False)
                time.sleep(0.05)
            return False

        def question(title="Share a screen"):
            v = wf("window-rules/list-views")
            v = v if isinstance(v, list) else v.get("views", [])
            return next((w for w in v if w.get("title") == title and w.get("mapped")), None)

        def picking():
            out = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "screenshot", "pickState"], env=env, capture_output=True, text=True).stdout
            return json.loads(out or "{}")

        def ask(iface, method, make):
            """A portal call left open: a dict that gets "r" (code, results) when it answers, and its request's path."""
            bus.n += 1
            token = f"zoria{bus.n}"
            path = f"/org/freedesktop/portal/desktop/request/{bus.sender}/{token}"
            got = {"path": path}
            bus.c.signal_subscribe(None, "org.freedesktop.portal.Request", "Response", path, None, 0, lambda *a: got.setdefault("r", a[5].unpack()))
            bus.call("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", iface, method, make(token))
            return got

        def share():
            r = bus.request("org.freedesktop.portal.ScreenCast", "CreateSession", lambda t: GLib.Variant("(a{sv})", (opts(t, session_handle_token=GLib.Variant("s", f"s{bus.n}")),)))
            s = r[1]["session_handle"]
            sel = ask("org.freedesktop.portal.ScreenCast", "SelectSources", lambda t: GLib.Variant("(oa{sv})", (s, opts(t, types=GLib.Variant("u", 1)))))
            until(lambda: "r" in sel or question(), 8)
            if "r" in sel and sel["r"][0] != 0:
                return s, sel
            begun = {"at": "SelectSources"} if question() else None
            if begun is None:
                got = ask("org.freedesktop.portal.ScreenCast", "Start", lambda t: GLib.Variant("(osa{sv})", (s, "", opts(t))))
                until(lambda: "r" in got or question(), 8)
                return s, got
            return s, sel

        def finish(s, got):
            """The rest of the call, once the window was answered: (code, streams)."""
            until(lambda: "r" in got)
            r = got.get("r")
            if r and r[0] == 0 and "streams" not in r[1]:
                r = bus.request("org.freedesktop.portal.ScreenCast", "Start", lambda t: GLib.Variant("(osa{sv})", (s, "", opts(t))))
            return (r[0], r[1].get("streams", [])) if r else (None, [])

        def nodes():
            try:
                dump = json.loads(subprocess.run(["pw-dump"], env=penv, capture_output=True, text=True, timeout=10).stdout or "[]")
            except ValueError:
                return []
            return [o["id"] for o in dump if (o.get("info", {}).get("props") or {}).get("media.class") == "Video/Source"]

        try:
            subprocess.run(["sh", "-c", '. "$1/scripts/session-common.sh"; zoria_portals wayfire', "sh", str(ROOT)], env=penv, check=True)
            written = (conf / "xdg-desktop-portal/wayfire-portals.conf").read_text()
            check("ScreenCast=zoria;wlr" in written and "Screenshot=zoria;wlr" in written, "the session's portals.conf: ZORIA first, wlr behind it")
            # XDG_DESKTOP_PORTAL_DIR names the backends' files and the settings both
            (data / "xdg-desktop-portal/portals/wayfire-portals.conf").write_text(written)
            start("store", "/usr/lib/xdg-permission-store")
            start("gtk", "/usr/lib/xdg-desktop-portal-gtk")
            start("pipewire", "pipewire")
            until(lambda: Path(env["XDG_RUNTIME_DIR"], "pipewire-0").exists())
            wlr = start("wlr", "/usr/lib/xdg-desktop-portal-wlr", "-l", "DEBUG")
            bus.wait_for("org.freedesktop.impl.portal.desktop.wlr")
            start("zoria", str(ROOT / "bin/zoria-portal"))
            bus.wait_for("org.freedesktop.impl.portal.desktop.zoria")
            start("portal", "/usr/lib/xdg-desktop-portal", "--verbose")
            bus.wait_for("org.freedesktop.portal.Desktop")
            time.sleep(1)
            check("screen" in (work / "wlr.log").read_text().split("chooser_cmd")[-1][:200], "wlr took the question from the file the session wrote")
            can = bus.call("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.DBus.Properties", "GetAll", GLib.Variant("(s)", ("org.freedesktop.portal.ScreenCast",)), "(a{sv})")[0]
            check(can.get("AvailableSourceTypes") == 1 and can.get("AvailableCursorModes", 0) > 0, f"what can be shared is told as wlr says it ({can})")

            s, got = share()
            check(bool(question()) and "r" not in got, "a screen asked for: the window opens, and nothing is shared yet")
            check(nodes() == [], "no stream while it asks")
            time.sleep(1)
            q = question()
            subprocess.run(["grim", str(shots / "portal-screen-question.png")], env=env)
            words = next((c for c in (f.read_bytes().replace(b"\0", b" ").decode(errors="replace") for f in Path("/proc").glob("[0-9]*/cmdline") if f.parent.joinpath("comm").read_text().startswith("zoria-files")) if "--choose screen" in c), "")
            check("--from-name " in words and len(words.split("--from-name ")[-1].strip()) > 2, f"it says who asks, by the program behind the connection ({words.split('screen', 1)[-1].strip()})")
            key("KEY_ENTER")
            code, streams = finish(s, got)
            check(code == 0 and len(streams) == 1, f"Share: one stream ({code}, {streams})")
            check(question() is None, "and the window is gone")
            closed = []
            bus.c.signal_subscribe(None, "org.freedesktop.portal.Session", "Closed", s, None, 0, lambda *a: closed.append(1))
            bus.call("org.freedesktop.portal.Desktop", s, "org.freedesktop.portal.Session", "Close")
            check(until(lambda: nodes() == []), "the app ends the session: the stream ends in the sharing backend too")

            s, got = share()
            time.sleep(1)
            key("KEY_DOWN")
            key("KEY_ENTER")
            code, streams = finish(s, got)
            where = streams[0][1].get("position") if streams else None
            check(code == 0 and where not in (None, (0, 0)), f"the second screen chosen is the one shared ({where})")
            bus.call("org.freedesktop.portal.Desktop", s, "org.freedesktop.portal.Session", "Close")
            until(lambda: nodes() == [])

            s, got = share()
            time.sleep(1)
            key("KEY_ESC")
            code, streams = finish(s, got)
            check(code not in (0, None) and not streams and nodes() == [], f"Esc: refused, nothing is shared ({code})")

            s, got = share()
            time.sleep(0.8)
            bus.call("org.freedesktop.portal.Desktop", got["path"], "org.freedesktop.portal.Request", "Close")
            check(until(lambda: question() is None) and nodes() == [], "the app gives up: the window goes, nothing is shared")
            s, got = share()
            time.sleep(0.8)
            check(bool(question()), "and the next one asks again")
            key("KEY_ESC")
            finish(s, got)

            got = ask("org.freedesktop.portal.Screenshot", "Screenshot", lambda t: GLib.Variant("(sa{sv})", ("", opts(t, interactive=GLib.Variant("b", True)))))
            check(until(lambda: picking().get("active")) and picking().get("who", "") != "", f"a picture asked for: pointed at on the desktop ({picking()})")
            time.sleep(0.5)
            key("KEY_S")
            key("KEY_ENTER")
            until(lambda: "r" in got)
            code, res = got.get("r", (None, {}))
            f = Path(GLib.filename_from_uri(res["uri"])[0]) if res.get("uri", "").startswith("file:") else None
            check(code == 0 and f and png_size(f) == (1280, 720) and oct(f.stat().st_mode)[-3:] == "600", f"the picture, readable by you alone ({code}, {f and f.name}, {f and png_size(f)})")
            got = ask("org.freedesktop.portal.Screenshot", "Screenshot", lambda t: GLib.Variant("(sa{sv})", ("", opts(t, interactive=GLib.Variant("b", True)))))
            until(lambda: picking().get("active"))
            time.sleep(0.5)
            key("KEY_ESC")
            until(lambda: "r" in got)
            check(got.get("r", (None,))[0] == 1, f"Esc: cancelled, no picture ({got.get('r')})")
            got = ask("org.freedesktop.portal.Screenshot", "Screenshot", lambda t: GLib.Variant("(sa{sv})", ("", opts(t, interactive=GLib.Variant("b", False)))))
            check(until(lambda: question("Take pictures of the screen")) and "r" not in got, f"one wanted without pointing is not simply given: you are asked first ({got.get('r')}, {picking()})")
            time.sleep(1)
            subprocess.run(["grim", str(shots / "portal-consent.png")], env=env)
            key("KEY_ENTER")
            until(lambda: "r" in got)
            code, res = got.get("r", (None, {}))
            f = Path(GLib.filename_from_uri(res["uri"])[0]) if res.get("uri", "").startswith("file:") else None
            check(code == 0 and f and png_size(f) == (2560, 720), f"Allow: the whole desktop, both screens ({code}, {f and png_size(f)})")
            got = ask("org.freedesktop.portal.Screenshot", "Screenshot", lambda t: GLib.Variant("(sa{sv})", ("", opts(t, interactive=GLib.Variant("b", False)))))
            check(until(lambda: "r" in got) and got["r"][0] == 0 and not question("Take pictures of the screen"), "and the next one without a question, as the window said")
            check(wlr.poll() is None, "wlr is alive after all of it")
        except (GLib.Error, KeyError, TypeError) as e:
            check(False, f"it went through ({type(e).__name__}: {e})")
        finally:
            for p in reversed(procs):
                with contextlib.suppress(ProcessLookupError):
                    os.killpg(p.pid, signal.SIGTERM)
            if fails:
                for n in ("zoria", "wlr", "portal"):
                    print(f"--- {n}\n" + "\n".join((work / f"{n}.log").read_text().splitlines()[-25:]))
    print("\n" + (f"{len(fails)} failed" if fails else "all good"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
