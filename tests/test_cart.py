#!/usr/bin/env python3
"""CART, the couch screen (ROADMAP Open work 7.5), in a private Wayfire session (tests/wsession.py).

    python3 tests/test_cart.py

A made-up Steam library (three games, one played yesterday), a Pictures and a Videos folder of its own and a player with
a queue on the session bus; nothing of yours is read. CART opens over everything; the home pivot offers the last game;
the arrows (fed for real through Wayfire's stipc plugin) walk the tiles and the pivots; the music pivot shows the track
and the queue; Esc goes home and then back to the desktop; and the shell logs no warning from any of it.
Screenshots: .work/shots/cart-*.png

    python3 tests/test_cart.py --stub     (internal: the MPRIS player with a TrackList)

Open work 7.7 (CART as the default interface) adds: pad.py's words, held state, guide long press and one source of
moves (a pretend pad, REVISH_CART_PAD_STUB, against keys fed for real); the search under Y across games, applications
(a desktop entry of the test's own) and files, typed with the pad on the keyboard on screen, with the real keys and
with a click; video thumbnails made into the freedesktop cache (ffmpegthumbnailer, and ffmpeg alone); gamescope's
command line (built, never started: REVISH_CART_DRYRUN=1 and a stub gamescope); the quick menu at the side; and the
question before sleep from the guide button's long press in a session that starts in CART (nothing sleeps: dry run).
Screenshots: .work/shots/cart-search*.png, cart-keyboard.png, cart-quick-menu.png, cart-gamescope.png, cart-sleep.png
"""
import json
import os
import re
import struct
import subprocess
import types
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
                            "-f", "lavfi", "-i", "anullsrc=r=44100:cl=stereo:d=3", "-shortest", "-c:v", "libx264", "-pix_fmt", "yuv420p",
                            "-c:a", "aac", str(vids / f"{n}.mkv")], check=True)
        else:
            (vids / f"{n}.mkv").write_bytes(b"")
        os.utime(vids / f"{n}.mkv", (time.time() - i * 7200, time.time() - i * 7200))
    music = base / "Music" / "Harbour Album"
    music.mkdir(parents=True)
    for i, n in enumerate(["01 Morning", "02 Noon", "03 Evening"]):           # three silent tracks, for CART's own player
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "anullsrc=r=44100:cl=stereo:d=30",
                        "-c:a", "libvorbis", str(music / f"{n}.ogg")], check=True)
    docs = base / "Documents"
    docs.mkdir()
    (docs / "orchard-notes.txt").write_text("rows of apple trees\n")
    apps = base / "data/applications"
    apps.mkdir(parents=True)
    (apps / "orchard-planner.desktop").write_text("[Desktop Entry]\nType=Application\nName=Orchard Planner\nGenericName=Garden planner\n"
                                                  "Exec=true\nIcon=applications-science\nKeywords=trees;garden;\n")
    gs = base / "bin/gamescope"                            # never run: CART only builds its command line (dry run)
    gs.parent.mkdir()
    gs.write_text("#!/bin/sh\nexit 0\n")
    gs.chmod(0o755)
    return steam, pics, vids


def unit_checks(check, base, vids):
    """Open work 7.7, the parts that need no session: pad.py, steam.py command, thumbs.py, files.py search."""
    sys.path.insert(0, str(ROOT / "modules/cart"))
    import pad as padmod
    import thumbs as thumbmod
    if padmod.evdev is not None:
        e = padmod.e
        t = [100.0]
        said = []

        class Dev:
            def capabilities(self, absinfo=False):
                return {e.EV_KEY: [e.BTN_SOUTH, e.BTN_EAST, e.BTN_MODE, e.BTN_START, e.BTN_SELECT], e.EV_ABS: []}
        p = padmod.Pad(Dev(), out=said.append, clock=lambda: t[0])

        def ev(code, value, kind=e.EV_KEY):
            p.event(types.SimpleNamespace(type=kind, code=code, value=value))
        ev(e.BTN_START, 1); ev(e.BTN_START, 0); ev(e.BTN_SELECT, 1); ev(e.BTN_SELECT, 0)
        check(said == ["menu", "select"], f"pad.py: Start says menu, Select says select {said}")
        said.clear()
        # the face buttons by place: an Xbox or Steam pad reports its X as BTN_X (= BTN_NORTH), a PlayStation pad by place
        xbox = types.SimpleNamespace(info=types.SimpleNamespace(vendor=0x045E), capabilities=Dev().capabilities)
        ps = types.SimpleNamespace(info=types.SimpleNamespace(vendor=0x054C), capabilities=Dev().capabilities)
        mx, mp = padmod.Pad(xbox, out=said.append).map, padmod.Pad(ps, out=said.append).map
        check((mx[e.BTN_NORTH], mx[e.BTN_WEST], mp[e.BTN_WEST], mp[e.BTN_NORTH]) == ("x", "y", "x", "y"),
              f"pad.py: X is the left face button, on an Xbox pad and a PlayStation pad ({mx[e.BTN_NORTH]}, {mp[e.BTN_WEST]})")
        ev(e.BTN_SOUTH, 1)
        busy = p.busy()
        ev(e.BTN_SOUTH, 0)
        check(said == ["accept"] and busy and not p.busy(), f"pad.py: a held button makes the pad busy (hold 1), released it is not {said}")
        said.clear()
        ev(e.BTN_MODE, 1); t[0] += 0.3; p.repeat(t[0]); ev(e.BTN_MODE, 0)
        check(said == ["leave"], f"pad.py: a short press on the guide button leaves {said}")
        said.clear()
        ev(e.BTN_MODE, 1); t[0] += 0.5; p.repeat(t[0]); t[0] += 0.4; p.repeat(t[0]); t[0] += 0.5; p.repeat(t[0]); ev(e.BTN_MODE, 0)
        check(said == ["guidelong"], f"pad.py: a long press says guidelong once, at 0.8 s, and nothing on release {said}")
        said.clear()
        w = padmod.Words(out=said.append, clock=lambda: t[0])
        w.word("right", "real"); t[0] += 0.02; w.word("right", "steam-virtual"); t[0] += 0.2; w.word("right", "steam-virtual")
        w.hold(True); w.hold(True); w.hold(False)
        check(said == ["right", "right", "hold 1", "hold 0"], f"pad.py: one word from two pads within 60 ms counts once; hold is said on change {said}")
        check(padmod.is_virtual("/dev/input/nonexistent", "Steam Virtual Gamepad"), "pad.py: Steam's virtual pad is known as virtual")
    else:
        check(False, "python-evdev is missing: pad.py's words were not checked")

    def command(opts, **envs):
        env = {**os.environ, "REVISH_CART_GAMESCOPE": str(base / "bin/gamescope"), "REVISH_CART_STEAM_RUNNING": "0", **envs}
        out = subprocess.run([sys.executable, str(ROOT / "modules/cart/steam.py"), "command", "401", json.dumps(opts)],
                             capture_output=True, text=True, env=env).stdout
        return json.loads(out or "{}")
    gs = str(base / "bin/gamescope")
    r = command({"gamescope": False})
    check(r.get("argv") == ["steam", "steam://rungameid/401"] and not r["gamescope"], f"gamescope off: plain Steam {r}")
    r = command({"gamescope": True, "full": True, "scale": "integer", "fps": 60, "width": 1920, "height": 1080})
    check(r.get("argv") == [gs, "-W", "1920", "-H", "1080", "-w", "1920", "-h", "1080", "-f", "-S", "integer", "-r", "60", "--",
                            "steam", "-silent", "steam://rungameid/401"] and r["gamescope"],
          f"gamescope on: size, full screen, integer scaling, 60 fps, Steam inside it {r.get('argv')}")
    r = command({"gamescope": True, "full": False, "scale": "stretch", "fps": 0, "width": 1280, "height": 720})
    check("-f" not in r["argv"] and r["argv"][r["argv"].index("-S") + 1] == "stretch" and "-r" not in r["argv"],
          f"gamescope windowed, stretched, no frame limit {r.get('argv')}")
    r = command({"gamescope": True}, REVISH_CART_GAMESCOPE="none")
    check(r.get("argv") == ["steam", "steam://rungameid/401"] and "not installed" in r["hint"], f"no gamescope: plain Steam and a hint {r}")
    r = command({"gamescope": True}, REVISH_CART_STEAM_RUNNING="1")
    check(r.get("argv") == ["steam", "steam://rungameid/401"] and "already running" in r["hint"], f"Steam already up: plain Steam and a hint {r}")

    # thumbnails: the freedesktop cache, MD5 of the URI, PNG with Thumb::URI and Thumb::MTime
    for tool in ("", "ffmpeg"):
        cache = base / f"cache-{tool or 'default'}"
        env = {**os.environ, "XDG_CACHE_HOME": str(cache), "REVISH_CART_THUMBNAILER": tool}
        video, empty = vids / "Sea trip.mkv", vids / "Birthday.mkv"
        out = subprocess.run([sys.executable, str(ROOT / "modules/cart/thumbs.py"), str(video), str(empty)], capture_output=True, text=True, env=env).stdout
        lines = [json.loads(x) for x in out.splitlines() if x.strip()]
        uri = thumbmod.uri(video)
        want = cache / "thumbnails/large" / (__import__("hashlib").md5(uri.encode()).hexdigest() + ".png")
        keys = thumbmod.text_keys(want.read_bytes()) if want.is_file() else {}
        check(len(lines) == 2 and lines[0].get("thumb") == str(want) and keys.get("Thumb::URI") == uri
              and keys.get("Thumb::MTime") == str(int(video.stat().st_mtime)) and want.read_bytes()[:4] == b"\x89PNG",
              f"thumbs.py ({tool or 'ffmpegthumbnailer when present'}): large/MD5(URI).png with Thumb::URI and Thumb::MTime {lines[:1]} {keys}")
        check(lines[1:] == [{"path": str(empty), "fail": True}] and any((cache / "thumbnails/fail/revish-cart").glob("*.png")),
              f"thumbs.py: an unreadable video is recorded under fail/ and not tried again {lines[1:]}")
    # files.py search
    env = {**os.environ, "REVISH_CART_SEARCH_DIRS": ":".join(str(base / d) for d in ("Pictures", "Videos", "Music", "Documents"))}
    found = json.loads(subprocess.run([sys.executable, str(ROOT / "modules/cart/files.py"), "search", "HOLIDAY"], capture_output=True, text=True, env=env).stdout)
    check(len(found) == 5 and all(f["kind"] == "picture" for f in found), f"files.py search: five pictures for 'HOLIDAY' {[f['name'] for f in found]}")
    found = json.loads(subprocess.run([sys.executable, str(ROOT / "modules/cart/files.py"), "search", "orch", "notes"], capture_output=True, text=True, env=env).stdout)
    check([f["name"] for f in found] == ["orchard-notes.txt"] and found[0]["kind"] == "file", f"files.py search: every word must be in the name {found}")


def mpris_face(cart, state, wait, key, env, check):
    """CART's own player as an MPRIS player (ROADMAP 180): seen by playerctl and by the shell's Media service, steered
    from outside without CART pausing itself, kept playing after CART is left (config.cartMusicKeeps) or stopped (off),
    and X on the home screen with no other player starts it. On entry CART holds "02 Noon", paused, on the music pivot."""
    def pctl(*args):
        return subprocess.run(["playerctl", *args], env=env, capture_output=True, text=True).stdout.strip()

    def media():
        out = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "media", "state"], env=env, capture_output=True, text=True).stdout.strip()
        return json.loads(out) if out.startswith("{") else {}

    def setting(value):
        subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "setting", "config.cartMusicKeeps", json.dumps(value)], env=env, capture_output=True)
        return wait(lambda s: s["keepsMusic"] is value, 4)

    have_pctl = subprocess.run(["sh", "-c", "command -v playerctl"], capture_output=True).returncode == 0
    s = state()
    check(s["mpris"].startswith("org.mpris.MediaPlayer2.zoria_cart.instance") and not s["mprisMissing"],
          f"CART's player has a track: its MPRIS face is up ({s['mpris']!r})")
    name = s["mpris"].split("org.mpris.MediaPlayer2.", 1)[-1]
    key("KEY_X")
    s = wait(lambda s: s["localPlaying"], 4)
    check(s["localPlaying"], "X plays it again")
    time.sleep(1.5)
    s = state()
    check(s["localPlaying"], "and it goes on playing: CART does not take its own face for another player and pause it")
    m = media()
    check(m.get("active") == s["mpris"] and m.get("playing") and "02 Noon" in m.get("label", ""),
          f"the shell's Media (the bar's chip, the popup, the media keys) shows CART's player ({m.get('active')!r}, {m.get('label')!r})")
    if have_pctl:
        check(name in pctl("-l").split(), f"playerctl lists it ({pctl('-l')!r})")
        check(pctl("-p", name, "metadata", "title") == "02 Noon" and pctl("-p", name, "status") == "Playing",
              f"playerctl reads the title and that it plays ({pctl('-p', name, 'metadata', 'title')!r})")
        pos = pctl("-p", name, "position")
        check(re.match(r"^\d+(\.\d+)?$", pos or "") is not None and float(pos) > 0, f"and the position ({pos!r})")
        pctl("-p", name, "pause")
    else:
        subprocess.run(["busctl", "--user", "call", s["mpris"], "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", "Pause"], env=env)
    s = wait(lambda s: not s["localPlaying"], 4)
    check(not s["localPlaying"], "a pause from outside (playerctl, else a D-Bus call) pauses it")
    if have_pctl:
        check(wait(lambda s: pctl("-p", name, "status") == "Paused", 3) and pctl("-p", name, "status") == "Paused", "and its face says Paused")
        pctl("-p", name, "play")
        s = wait(lambda s: s["localPlaying"], 4)
        check(s["localPlaying"], "a play from outside plays it")

    # leaving CART keeps the music (config.cartMusicKeeps, on by default), steered from outside
    key("KEY_F10")
    s = wait(lambda s: s["active"] is False, 4)
    time.sleep(1.0)
    s = state()
    check(s["active"] is False and s["keepsMusic"] and s["localPlaying"] and s["mpris"] != "",
          f"left CART, the music goes on and its face stays ({s['localPlaying']}, {s['mpris']!r})")
    if have_pctl:
        pctl("-p", name, "next")
        s = wait(lambda s: s["localTrack"] == "03 Evening", 4)
        check(s["localTrack"] == "03 Evening" and s["localPlaying"], f"playerctl next goes to the next track ({s['localTrack']!r})")
        check(wait(lambda s: pctl("-p", name, "metadata", "title") == "03 Evening", 3) and pctl("-p", name, "metadata", "title") == "03 Evening",
              "and the face names it")
        pctl("-p", name, "stop")
    else:
        subprocess.run(["busctl", "--user", "call", s["mpris"], "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", "Stop"], env=env)
    s = wait(lambda s: s["mpris"] == "" and s["localTrack"] == "", 4)
    check(s["mpris"] == "" and s["localTrack"] == "" and not s["localPlaying"], "stop from outside: the music stops and the face goes away")
    if have_pctl:
        time.sleep(0.5)
        check(name not in pctl("-l").split(), f"playerctl no longer lists it ({pctl('-l')!r})")

    # on the home screen, X with no other player starts CART's own music
    cart("open")
    s = wait(lambda s: s["active"] and s["focus"] != "", 4)
    cart("pivot", "home")
    time.sleep(0.6)
    key("KEY_X")
    s = wait(lambda s: s["localPlaying"] and s["mpris"] != "", 5)
    check(s["localPlaying"] and s["localTrack"] == "01 Morning" and s["mpris"] != "",
          f"home, X, no other player: CART plays your music, from the first track, with its face ({s['localTrack']!r})")

    # config.cartMusicKeeps off: leaving stops the music as before
    s = setting(False)
    check(s["keepsMusic"] is False, "config.cartMusicKeeps switched off")
    cart("close")
    s = wait(lambda s: s["active"] is False and s["localTrack"] == "" and s["mpris"] == "", 4)
    check(not s["localPlaying"] and s["localTrack"] == "" and s["mpris"] == "", "with it off, leaving CART stops the music and the face goes")
    s = setting(True)
    check(s["keepsMusic"] is True, "config.cartMusicKeeps on again")
    cart("open")
    s = wait(lambda s: s["active"] and s["focus"] != "", 4)
    cart("pivot", "music")
    time.sleep(0.8)
    cart("focus", "m:1")
    key("KEY_ENTER")
    s = wait(lambda s: s["localPlaying"], 6)
    key("KEY_X")
    s = wait(lambda s: not s["localPlaying"], 4)
    check(s["localTrack"] == "02 Noon" and not s["localPlaying"], f"back as it was: 02 Noon, paused ({s['localTrack']!r})")


def seventy_seven(cart, state, wait, key, shot, wf, pad_file, base, env, check):
    """Open work 7.7 in the session: thumbnails, one source of moves, the search and its keyboard, gamescope, the quick
    menu and sleep."""
    def padsay(*words):
        with open(pad_file, "a") as f:
            f.write("".join(w + "\n" for w in words))
        time.sleep(0.3)

    def reopen():                                          # pad.py starts again with CART: wait for it before it is spoken to
        cart("open")
        return wait(lambda s: s["active"] and s["focus"] != "" and s["pad"] == "Stub Pad", 6)

    cart("open")
    s = wait(lambda s: s.get("active") and s.get("focus") == "home:continue" and s.get("videoThumbs") == 1, 20)
    thumbs = list((Path(env["REVISH_WORK"]) / "cache/thumbnails/large").glob("*.png"))
    check(s.get("videoThumbs") == 1 and s.get("thumbsMade", 0) >= 1 and len(thumbs) == 1,
          f"a video with no thumbnail gets one, made in the background into the cache ({s.get('videoThumbs')}, {[t.name for t in thumbs]})")

    # ---- one source of moves: the pad wins over Steam's echo of it as keys; with no pad the keys count at once
    pad_file.write_text("")
    s = wait(lambda s: s.get("pad") == "Stub Pad", 5)
    check(s.get("pad") == "Stub Pad", f"a pad comes ({s.get('pad')!r})")
    padsay("hold 1", "right")
    key("KEY_RIGHT")                                       # Steam's desktop layout: the same press as a key, while held
    padsay("hold 0")
    s = state()
    check(s["focus"] == "home:games" and s["echoes"] >= 1, f"pad and key for one press: one move, the key dropped ({s['focus']}, echoes {s['echoes']})")
    e0 = s["echoes"]
    with open(pad_file, "a") as f:
        f.write("left\n")
    key("KEY_LEFT")                                        # the echo without a held state: within 150 ms of the pad's word
    time.sleep(0.4)
    s = state()
    check(s["focus"] == "home:continue" and s["echoes"] == e0 + 1, f"a key right after the pad's word is its echo ({s['focus']}, echoes {s['echoes']})")
    time.sleep(0.4)
    key("KEY_RIGHT")                                       # the pad idle: a real key still counts (after 70 ms)
    time.sleep(0.2)
    check(state()["focus"] == "home:games", f"with the pad idle the keyboard still moves ({state()['focus']})")
    padsay("left")
    wait(lambda s: s["focus"] == "home:continue", 4)
    check(state()["focus"] == "home:continue", f"the pad's own word moves ({state()['focus']})")

    # ---- the search under Y, typed on the keyboard on screen with the pad
    padsay("y")
    s = wait(lambda s: s.get("searching"), 3)
    check(s["searching"] and s["typing"] and s["oskKey"] == "q", f"Y opens the search with the keyboard on screen ({s['searching']}, {s['oskKey']!r})")
    padsay(*["right"] * 8, "accept", *["left"] * 5, "accept", "down", "down", "left", "accept")       # o, r, c
    s = wait(lambda s: s["query"] == "orc", 6)
    check(s["query"] == "orc", f"the D-pad walks the keys and A types: {s['query']!r}")
    padsay("x")
    wait(lambda s: s["query"] == "orc ", 4)
    check(state()["query"] == "orc ", f"X is a space ({state()['query']!r})")
    padsay("back")
    wait(lambda s: s["query"] == "orc", 4)
    check(state()["query"] == "orc", f"B rubs out ({state()['query']!r})")
    s = wait(lambda s: {"s:game:402", "s:app:orchard-planner", "s:file:" + str(base / "Documents/orchard-notes.txt")} <= set(s["results"]), 6)
    check({"s:game:402", "s:app:orchard-planner", "s:file:" + str(base / "Documents/orchard-notes.txt")} <= set(s["results"])
          and s["results"][0] == "s:game:402", f"the hits: a game, an application and a file ({s['results']})")
    time.sleep(0.6)
    shot("keyboard")
    padsay("menu")
    s = wait(lambda s: not s["typing"] and s["focus"] == "s:game:402", 4)
    check(not s["typing"] and s["focus"] == "s:game:402", f"Start is done: the focus goes to the first hit ({s['focus']})")
    time.sleep(0.5)
    shot("search")
    hits = s["results"]
    padsay("right")
    wait(lambda s: s["focus"] == hits[2], 4)
    check(len(hits) > 2 and state()["focus"] == hits[2], f"the hits are tiles walked with the pad, two rows of them ({state()['focus']})")
    padsay("left", "accept")
    s = wait(lambda s: not s["active"], 4)
    check(s["lastLaunch"] == ["steam", "steam://rungameid/402"] and not s["active"],
          f"A on a game's hit starts it (gamescope off by default) and leaves CART ({s['lastLaunch']})")

    # the real keys type too, and a click types the key under the pointer
    reopen()
    padsay("y")
    for k in ("KEY_H", "KEY_O", "KEY_L"):
        key(k)
    s = wait(lambda s: s["query"] == "hol" and len([r for r in s["results"] if r.startswith("s:file:")]) == 5, 5)
    check(s["query"] == "hol" and len([r for r in s["results"] if "holiday" in r]) == 5, f"the real keyboard types into the search: {s['query']!r}, {len(s['results'])} hits")
    time.sleep(0.5)
    shot("search-pictures")
    # the 'i' key: the keyboard's place on a 1280x720 output (u = 0.8; CartScreen's osk: x 64, width 880, rows 51.2 + 6.4)
    keyw = (880 - 9 * 6.4) / 10
    x, y = 64 + 7 * (keyw + 6.4) + keyw / 2, 720 - 96 * 0.8 - (5 * 51.2 + 4 * 6.4) + 1 * (51.2 + 6.4) + 25.6
    wf("stipc/move_cursor", {"x": int(x), "y": int(y)})
    wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": "full"})
    time.sleep(0.4)
    check(state()["query"] == "holi", f"a click on a key types it ({state()['query']!r})")
    key("KEY_ESC")
    s = state()
    check(not s["searching"] and s["active"], f"Esc closes the search, CART stays ({s['searching']})")

    # ---- gamescope: a game's own choice from Start on its cover; the launch is only built (dry run)
    cart("pivot", "games")
    time.sleep(0.8)
    cart("focus", "game:401")
    padsay("menu")
    s = wait(lambda s: s["side"] == "game", 4)
    check(s["side"] == "game" and s["sideGame"] == "401", f"Start on a cover opens that game's gamescope choice ({s['side']}, {s['sideGame']})")
    padsay("accept", "down", "down", "right", "down", "right", "right", "right", "right")      # on, scaling: stretch, 30 40 45 60 fps
    time.sleep(0.4)
    shot("gamescope")
    padsay("down", "down", "accept")                                                           # play
    s = wait(lambda s: s["lastLaunch"] and s["lastLaunch"][0].endswith("gamescope"), 5)
    a = s["lastLaunch"]
    check(a[:1] == [str(base / "bin/gamescope")] and "-f" in a and a[a.index("-S") + 1] == "stretch" and a[a.index("-r") + 1] == "60"
          and a[-4:] == ["--", "steam", "-silent", "steam://rungameid/401"] and "-W" in a,
          f"the game starts in gamescope: full screen, stretched, 60 fps, Steam inside ({a})")
    (base / "bin/gamescope").unlink()                      # gamescope gone: the game starts as usual, and CART says why
    reopen()
    cart("pivot", "games")
    time.sleep(0.8)
    cart("focus", "game:401")
    padsay("accept")
    s = wait(lambda s: "not installed" in s["hint"], 5)
    check(s["lastLaunch"] == ["steam", "steam://rungameid/401"] and "not installed" in s["hint"],
          f"no gamescope: plain Steam and a hint on screen ({s['lastLaunch']}, {s['hint']!r})")
    time.sleep(0.5)
    shot("gamescope-hint")
    wait(lambda s: not s["active"], 8)

    # ---- the quick menu at the side (Select), and sleep from the guide button's long press
    reopen()
    padsay("select")
    s = wait(lambda s: s["side"] == "quick", 4)
    check(s["side"] == "quick", f"Select opens the quick menu ({s['side']!r})")
    time.sleep(0.6)
    shot("quick-menu")
    padsay("down", "down", "down")
    s = wait(lambda s: s["sideRow"] == 3, 4)
    check(s["sideRow"] == 3, f"the D-pad walks its rows: volume, brightness, performance, gamescope ({s['sideRow']})")
    padsay("right")
    time.sleep(0.4)
    padsay("right")                                        # gamescope default on and off again (Settings.setConfig)
    padsay("back")
    check(wait(lambda s: s["side"] == "", 4)["side"] == "", "B closes it")
    padsay("guidelong")
    s = wait(lambda s: s["side"] == "sleep", 4)
    check(s["sessionCart"] and s["side"] == "sleep", f"in a session that starts in CART a long press on guide asks to sleep ({s['side']!r})")
    time.sleep(0.5)
    shot("sleep")
    padsay("down", "accept")
    s = wait(lambda s: s["side"] == "", 4)
    check(s["side"] == "" and s["lastAction"] == "", "'stay awake' does nothing")
    padsay("guidelong", "accept")
    s = wait(lambda s: s["lastAction"] == "suspend", 4)
    check(s["lastAction"] == "suspend" and s["side"] == "", f"A on 'sleep now' suspends (dry run: systemctl suspend not called) ({s['lastAction']!r})")
    padsay("select", "up", "accept")                       # the last row: leave
    check(wait(lambda s: s["active"] is False, 4)["active"] is False, "the quick menu's last row leaves")

    # ---- the pad goes: the keys count at once again
    reopen()
    pad_file.unlink()
    s = wait(lambda s: s["pad"] == "", 4)
    check(s["pad"] == "", f"the pad went ({s['pad']!r})")
    key("KEY_RIGHT")
    check(state()["focus"] == "home:games", f"with no pad a key moves at once ({state()['focus']})")
    cart("close")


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
    unit_checks(check, base, vids)
    out = subprocess.run([sys.executable, str(ROOT / "modules/cart/steam.py"), str(steam)], capture_output=True, text=True).stdout
    lib = json.loads(out or "[]")
    check([g["name"] for g in lib] == ["Lantern Keeper of the Long Night", "Orchard Rally", "Quiet Harbour"] and lib[0]["tall"].endswith("library_600x900.jpg"),
          f"steam.py reads the library, most recently played first, without the redistributables {[g['name'] for g in lib]}")

    pad_file = base / "pad"
    extra = {"REVISH_CART_STEAM": str(steam), "REVISH_CART_PICTURES": str(pics), "REVISH_CART_VIDEOS": str(vids), "REVISH_CART_MUSIC": str(base / "Music"),
             # Open work 7.7: a pretend pad, our own search folders and application, a stub gamescope that is never started
             # (dry run: nothing is launched and nothing sleeps), Steam counted as not running, a session that starts in CART
             "REVISH_CART_PAD_STUB": str(pad_file), "REVISH_CART_DRYRUN": "1", "REVISH_CART_GAMESCOPE": str(base / "bin/gamescope"),
             "REVISH_CART_STEAM_RUNNING": "0", "REVISH_CART_AT_START": "1", "XDG_DATA_HOME": str(base / "data"),
             "REVISH_CART_SEARCH_DIRS": ":".join(str(base / d) for d in ("Pictures", "Videos", "Music", "Documents"))}
    log_copy = SHOTS / "cart-session.log"
    with session("STANDARD", plugins_extra=("stipc",), env_extra=extra) as env:
        player = subprocess.Popen([sys.executable, __file__, "--stub"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            def cart(*args):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "cart", *args], env=env, capture_output=True, text=True).stdout.strip()

            def state():
                # the IPC has no answer for the moment the shell reloads (a file of it changed): ask again
                for _ in range(40):
                    out = cart("state")
                    if out.startswith("{"):
                        return json.loads(out)
                    time.sleep(0.25)
                return {}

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
                    try:
                        if cond(s):
                            return s
                    except (KeyError, TypeError, IndexError):
                        pass
                    time.sleep(0.3)
                return state()

            time.sleep(1.5)
            # a shell slow to start (a loaded machine) has no CART to ask yet: wait for its first answer
            wait(lambda s: "active" in s, 30)
            check(state().get("active") is False, "CART is closed at the start")
            cart("open")
            s = wait(lambda s: s.get("games") == 3 and s.get("pictures") == 5 and s.get("videos") == 3 and s.get("focus"))
            check(s.get("active") and s["pivot"] == "home", f"open: CART is up on the home pivot {s.get('pivot')}")
            check(s["games"] == 3 and s["lastGame"] == "Lantern Keeper of the Long Night", f"the library is read, the last game is offered ({s.get('lastGame')!r})")
            check(s["pictures"] == 5 and s["videos"] == 3, f"the newest pictures and videos ({s['pictures']}, {s['videos']})")
            check(s["focus"] == "home:continue", f"the focus starts on CONTINUE ({s['focus']})")
            check(s.get("silent") is True, "a test session is silent: CART's player and viewer play muted")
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
            mpris_face(cart, state, wait, key, env, check)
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
            time.sleep(1.0)
            seventy_seven(cart, state, wait, key, shot, wf, pad_file, base, env, check)
            time.sleep(1.0)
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
