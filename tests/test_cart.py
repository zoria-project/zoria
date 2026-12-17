#!/usr/bin/env python3
"""CART, the couch screen (ROADMAP Open work 7.5), in a private Wayfire session (tests/wsession.py).

    python3 tests/test_cart.py

A made-up Steam library (three games, one played yesterday), a Pictures and a Videos folder of its own and a player with
a queue on the session bus; nothing of yours is read. CART opens over everything; the home pivot offers the last game;
the arrows (fed for real through Wayfire's stipc plugin) walk the tiles and the pivots; the music pivot shows the track
and the queue; Esc goes home and then back to the desktop; and the shell logs no warning from any of it.
Screenshots: .work/shots/cart-*.png

    python3 tests/test_cart.py --stub     (internal: the MPRIS player with a TrackList)
"""
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"
ROOT_IF, PLAYER_IF, TL_IF = "org.mpris.MediaPlayer2", "org.mpris.MediaPlayer2.Player", "org.mpris.MediaPlayer2.TrackList"
TRACKS = [("Low Tide", "Harbour Lights"), ("Paper Moons", "Harbour Lights"), ("Night Ferry", "Okra Quartet"), ("Glass Hours", "Okra Quartet")]


def stub():
    import dbus
    import dbus.mainloop.glib
    import dbus.service
    from gi.repository import GLib

    def meta(i):
        t, a = TRACKS[i]
        return dbus.Dictionary({"mpris:trackid": dbus.ObjectPath(f"/org/cart/track/{i}"), "xesam:title": t, "xesam:album": "Tidal Sketches",
                                "xesam:artist": dbus.Array([a], signature="s"), "mpris:length": dbus.Int64(200_000_000)}, signature="sv")

    class Stub(dbus.service.Object):
        def __init__(self, bus):
            super().__init__(bus, "/org/mpris/MediaPlayer2")
            self.props = {
                ROOT_IF: {"CanQuit": False, "CanRaise": False, "HasTrackList": True, "Identity": "Cart Test Player", "DesktopEntry": "carttest",
                          "SupportedUriSchemes": dbus.Array(["file"], signature="s"), "SupportedMimeTypes": dbus.Array(["audio/flac"], signature="s")},
                PLAYER_IF: {"PlaybackStatus": "Playing", "LoopStatus": "None", "Rate": 1.0, "Shuffle": False, "Volume": 1.0, "Position": dbus.Int64(64_000_000),
                            "MinimumRate": 1.0, "MaximumRate": 1.0, "CanGoNext": True, "CanGoPrevious": True, "CanPlay": True, "CanPause": True,
                            "CanSeek": False, "CanControl": True, "Metadata": meta(0)},
                TL_IF: {"Tracks": dbus.Array([dbus.ObjectPath(f"/org/cart/track/{i}") for i in range(len(TRACKS))], signature="o"), "CanEditTracks": False},
            }

        @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature="ss", out_signature="v")
        def Get(self, interface, name):
            return self.props[interface][name]

        @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature="s", out_signature="a{sv}")
        def GetAll(self, interface):
            return self.props.get(interface, {})

        @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature="ssv")
        def Set(self, interface, name, value):
            self.props[interface][name] = value

        @dbus.service.signal(dbus.PROPERTIES_IFACE, signature="sa{sv}as")
        def PropertiesChanged(self, interface, changed, invalidated):
            pass

        def status(self, s):
            self.props[PLAYER_IF]["PlaybackStatus"] = s
            self.PropertiesChanged(PLAYER_IF, {"PlaybackStatus": s}, [])

        @dbus.service.method(PLAYER_IF)
        def PlayPause(self):
            self.status("Paused" if self.props[PLAYER_IF]["PlaybackStatus"] == "Playing" else "Playing")

        @dbus.service.method(PLAYER_IF)
        def Play(self):
            self.status("Playing")

        @dbus.service.method(PLAYER_IF)
        def Pause(self):
            self.status("Paused")

        @dbus.service.method(PLAYER_IF)
        def Next(self):
            pass

        @dbus.service.method(PLAYER_IF)
        def Previous(self):
            pass

        @dbus.service.method(TL_IF, in_signature="ao", out_signature="aa{sv}")
        def GetTracksMetadata(self, ids):
            return [meta(int(str(i).rsplit("/", 1)[1])) for i in ids]

        @dbus.service.method(TL_IF, in_signature="o")
        def GoTo(self, tid):
            m = meta(int(str(tid).rsplit("/", 1)[1]))
            self.props[PLAYER_IF]["Metadata"] = m
            self.PropertiesChanged(PLAYER_IF, {"Metadata": m}, [])

    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    bus = dbus.SessionBus()
    name = dbus.service.BusName("org.mpris.MediaPlayer2.carttest", bus)  # noqa: F841
    Stub(bus)
    GLib.MainLoop().run()


def png(path, w, h, a, b):
    """A plain two-colour gradient, so the tiles have something to show."""
    rows = b"".join(b"\0" + bytes(int(a[k] + (b[k] - a[k]) * (x + y) / (w + h)) for x in range(w) for k in range(3)) for y in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)  # noqa: E731
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def fixtures(base):
    steam = base / "Steam"
    (steam / "steamapps").mkdir(parents=True)
    (steam / "steamapps/libraryfolders.vdf").write_text('"libraryfolders"\n{\n\t"0"\n\t{\n\t\t"path"\t\t"%s"\n\t}\n}\n' % steam)
    now = int(time.time())
    games = [("401", "Lantern Keeper of the Long Night", now - 86400 - 600), ("402", "Orchard Rally", now - 9 * 86400), ("403", "Quiet Harbour", 0)]
    colours = [((40, 70, 110), (200, 140, 60)), ((30, 90, 60), (220, 210, 120)), ((90, 40, 80), (40, 40, 60))]
    for (appid, name, last), (a, b) in zip(games, colours):
        (steam / f"steamapps/appmanifest_{appid}.acf").write_text(
            f'"AppState"\n{{\n\t"appid"\t\t"{appid}"\n\t"name"\t\t"{name}"\n\t"StateFlags"\t\t"4"\n\t"LastPlayed"\t\t"{last}"\n}}\n')
        d = steam / "appcache/librarycache" / appid
        d.mkdir(parents=True)
        png(d / "library_600x900.jpg", 120, 180, a, b)          # Qt reads a picture by its contents, whatever its name says
        png(d / "header.jpg", 230, 108, a, b)
    (steam / "steamapps/appmanifest_228980.acf").write_text('"AppState"\n{\n\t"appid"\t\t"228980"\n\t"name"\t\t"Steamworks Common Redistributables"\n}\n')
    pics = base / "Pictures"
    pics.mkdir()
    for i, (a, b) in enumerate([((20, 60, 90), (240, 200, 160)), ((80, 20, 30), (250, 160, 90)), ((10, 50, 30), (120, 200, 170)),
                                ((40, 40, 40), (200, 200, 210)), ((60, 30, 90), (230, 150, 200))]):
        png(pics / f"holiday-{i + 1}.png", 160, 120, a, b)
        os.utime(pics / f"holiday-{i + 1}.png", (time.time() - i * 3600, time.time() - i * 3600))
    vids = base / "Videos"
    vids.mkdir()
    for i, n in enumerate(["Sea trip", "Birthday", "Garden timelapse"]):
        if i == 0:                                         # one real video, for CART's own player (3 s, a test card and a tone)
            subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "testsrc=size=320x180:rate=25:duration=3",
                            "-f", "lavfi", "-i", "sine=frequency=440:duration=3", "-shortest", "-c:v", "libx264", "-pix_fmt", "yuv420p",
                            "-c:a", "aac", str(vids / f"{n}.mkv")], check=True)
        else:
            (vids / f"{n}.mkv").write_bytes(b"")
        os.utime(vids / f"{n}.mkv", (time.time() - i * 7200, time.time() - i * 7200))
    music = base / "Music" / "Harbour Album"
    music.mkdir(parents=True)
    for i, n in enumerate(["01 Morning", "02 Noon", "03 Evening"]):           # three short tones, for CART's own player
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", f"sine=frequency={330 + 110 * i}:duration=4",
                        "-c:a", "libvorbis", str(music / f"{n}.ogg")], check=True)
    return steam, pics, vids


def main():
    from wsession import session
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    base = Path(tempfile.mkdtemp(prefix="revish-cart-"))
    steam, pics, vids = fixtures(base)
    out = subprocess.run([sys.executable, str(ROOT / "modules/cart/steam.py"), str(steam)], capture_output=True, text=True).stdout
    lib = json.loads(out or "[]")
    check([g["name"] for g in lib] == ["Lantern Keeper of the Long Night", "Orchard Rally", "Quiet Harbour"] and lib[0]["tall"].endswith("library_600x900.jpg"),
          f"steam.py reads the library, most recently played first, without the redistributables {[g['name'] for g in lib]}")

    extra = {"REVISH_CART_STEAM": str(steam), "REVISH_CART_PICTURES": str(pics), "REVISH_CART_VIDEOS": str(vids), "REVISH_CART_MUSIC": str(base / "Music")}
    log_copy = SHOTS / "cart-session.log"
    with session("STANDARD", plugins_extra=("stipc",), env_extra=extra) as env:
        player = subprocess.Popen([sys.executable, __file__, "--stub"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            def cart(*args):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "cart", *args], env=env, capture_output=True, text=True).stdout.strip()

            def state():
                return json.loads(cart("state") or "{}")

            def wf(method, data=None):
                r = subprocess.run([str(ROOT / "bin/revish-helper"), "wf", method] + ([json.dumps(data)] if data is not None else []),
                                   env=env, capture_output=True, text=True)
                return r.stdout

            def key(name):
                wf("stipc/feed_key", {"key": name, "state": True})
                wf("stipc/feed_key", {"key": name, "state": False})
                time.sleep(0.35)

            def shot(name):
                p = SHOTS / f"cart-{name}.png"
                subprocess.run(["grim", str(p)], env=env, check=True)
                return p

            def wait(cond, t=8.0):
                t0 = time.time()
                while time.time() - t0 < t:
                    s = state()
                    if cond(s):
                        return s
                    time.sleep(0.3)
                return state()

            time.sleep(1.5)
            check(state().get("active") is False, "CART is closed at the start")
            cart("open")
            s = wait(lambda s: s.get("games") == 3 and s.get("pictures") == 5 and s.get("videos") == 3 and s.get("focus"))
            check(s.get("active") and s["pivot"] == "home", f"open: CART is up on the home pivot {s.get('pivot')}")
            check(s["games"] == 3 and s["lastGame"] == "Lantern Keeper of the Long Night", f"the library is read, the last game is offered ({s.get('lastGame')!r})")
            check(s["pictures"] == 5 and s["videos"] == 3, f"the newest pictures and videos ({s['pictures']}, {s['videos']})")
            check(s["focus"] == "home:continue", f"the focus starts on CONTINUE ({s['focus']})")
            time.sleep(1.0)
            shot("home")
            key("KEY_RIGHT")
            check(state()["focus"] == "home:games", f"Right walks to the games tile ({state()['focus']})")
            key("KEY_RIGHT"); key("KEY_DOWN")
            check(state()["focus"] == "home:pictures", f"Right, Down: the pictures tile ({state()['focus']})")
            key("KEY_RIGHT")
            check(state()["focus"] == "home:desktop", f"Right: the wide tile beside it ({state()['focus']})")
            key("KEY_UP")
            check(state()["focus"] == "home:siphon", f"Up: the SIPHON queue ({state()['focus']})")
            key("KEY_DOWN"); key("KEY_DOWN")
            check(state()["focus"] == "home:playing", f"Down, Down: the now-playing strip ({state()['focus']})")
            key("KEY_LEFT")
            check(state()["pivot"] == "settings", f"Left off the left end: the pivot before, round to settings ({state()['pivot']})")
            key("KEY_TAB")
            check(state()["pivot"] == "home" and state()["focus"] == "home:playing", f"Tab: home again, where the focus was ({state()['focus']})")
            key("KEY_E")
            check(state()["pivot"] == "games", f"E: the next pivot ({state()['pivot']})")
            s = wait(lambda s: s["focus"] == "games:bigpicture", 3)
            check(s["focus"] == "games:bigpicture", f"the games pivot starts on Big Picture ({s['focus']})")
            key("KEY_RIGHT")
            check(state()["focus"] == "game:401", f"Right: the first cover is the last game played ({state()['focus']})")
            time.sleep(0.6)
            shot("games")
            key("KEY_RIGHT")
            check(state()["focus"] == "game:403", f"Right: the next column of covers ({state()['focus']})")
            key("KEY_RIGHT")
            check(state()["pivot"] == "music", f"walking off the right end of a page goes to the next pivot ({state()['pivot']})")
            s = wait(lambda s: s.get("queue") == 4 and s.get("title") == "Low Tide", 6)
            check(s["queueHas"] and s["queue"] == 4 and s["title"] == "Low Tide" and s["playing"], f"music: the track and its queue of four ({s.get('queue')}, {s.get('title')!r})")
            time.sleep(1.0)
            shot("music")
            key("KEY_X")
            s = wait(lambda s: not s["playing"], 4)
            check(not s["playing"], "X pauses the player")
            key("KEY_X")
            cart("focus", "q:/org/cart/track/2")
            key("KEY_ENTER")
            s = wait(lambda s: s["title"] == "Night Ferry", 5)
            check(s["title"] == "Night Ferry", f"Enter on a queued track plays it ({s['title']!r})")
            # no other player: CART plays your Music folder itself (the user, 2026-12-16)
            player.terminate()
            player.wait(5)
            s = wait(lambda s: s["localMode"] and s["music"] == 3, 10)
            check(s["localMode"] and s["music"] == 3, f"with no player the music pivot offers your music ({s['music']} tracks)")
            cart("pivot", "music")
            time.sleep(0.8)
            cart("focus", "m:1")
            key("KEY_ENTER")
            s = wait(lambda s: s["localPlaying"], 6)
            check(s["localPlaying"] and s["localTrack"] == "02 Noon", f"Enter on a track plays it inside CART ({s['localTrack']!r})")
            time.sleep(1.0)
            shot("music-local")
            key("KEY_X")
            s = wait(lambda s: not s["localPlaying"], 4)
            check(not s["localPlaying"], "X pauses it")
            for name in ("video", "pictures", "apps", "settings"):
                check(cart("pivot", name) == "true", f"pivot {name}")
                time.sleep(1.0)
                st = state()
                check(st["focus"] != "", f"{name}: a tile has the focus ({st['focus']})")
                shot(name)
            # a video and a picture play inside CART, not in another application (the user, 2026-12-16)
            cart("pivot", "video")
            time.sleep(0.8)
            cart("focus", "video:" + str(vids / "Sea trip.mkv"))
            key("KEY_ENTER")
            s = wait(lambda s: s["viewing"].startswith("video:") and s["viewState"] == "playing", 8)
            check(s["viewing"] == "video:" + str(vids / "Sea trip.mkv") and s["viewState"] == "playing",
                  f"Enter on a video plays it inside CART ({s['viewing']!r}, {s['viewState']!r})")
            check(s["active"], "and CART stays open")
            time.sleep(1.0)
            shot("viewer-video")
            key("KEY_ENTER")
            s = wait(lambda s: s["viewState"] == "paused", 4)
            check(s["viewState"] == "paused", f"Enter pauses it ({s['viewState']!r})")
            key("KEY_ESC")
            s = wait(lambda s: s["viewing"] == "", 3)
            check(s["viewing"] == "" and s["active"] and s["pivot"] == "video", "Esc goes back to the videos")
            cart("pivot", "pictures")
            time.sleep(0.8)
            cart("focus", "picture:" + str(pics / "holiday-1.png"))
            key("KEY_ENTER")
            s = wait(lambda s: s["viewState"] == "shown", 5)
            check(s["viewing"] == "picture:" + str(pics / "holiday-1.png") and s["viewState"] == "shown",
                  f"Enter on a picture shows it inside CART ({s['viewing']!r})")
            key("KEY_RIGHT")
            s = wait(lambda s: s["viewing"].endswith("holiday-2.png"), 3)
            check(s["viewing"].endswith("holiday-2.png"), f"Right: the next picture ({s['viewing']!r})")
            shot("viewer-picture")
            key("KEY_ESC")
            s = wait(lambda s: s["viewing"] == "", 3)
            check(s["viewing"] == "" and s["pivot"] == "pictures", "Esc goes back to the pictures")
            key("KEY_ESC")
            check(state()["pivot"] == "home" and state()["active"], "Esc on a pivot goes home")
            key("KEY_ESC")
            check(state()["active"] is False, "Esc on home leaves CART for the desktop")
            time.sleep(0.8)
            shot("left")
            cart("open")
            time.sleep(0.8)
            cart("key", "leave")
            check(state()["active"] is False, "the pad's guide button (key leave) leaves at once")
            time.sleep(2.0)
        finally:
            player.terminate()
            try:
                log_copy.write_text((Path(env["REVISH_WORK"]) / "qs2.log").read_text(errors="replace"))
            except OSError:
                pass

    log = re.sub(r"\x1b\[[0-9;]*m", "", log_copy.read_text(errors="replace") if log_copy.exists() else "")
    bad = [line for line in log.splitlines() if re.search(r"\b(WARN|ERROR)\b", line) and re.search(r"modules/cart|Cart\.qml|CartScreen|CartTile|CartStyle", line)]
    check(not bad, f"no warnings from CART {bad[:4]}")
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    if sys.argv[1:] == ["--stub"]:
        stub()
    else:
        sys.exit(main())
