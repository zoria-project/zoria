#!/usr/bin/env python3
"""CART's own music player, seen from outside: an MPRIS face on the session bus, so the bar's media chip, the media
popup, the media keys and playerctl can see and steer the music CART plays itself (services/Cart.qml, ROADMAP 180).

    mpris.py                    owns org.mpris.MediaPlayer2.zoria_cart.instance<PID> while it runs

The shell writes one JSON line on stdin each time something changes:

    {"title", "artist", "album", "path", "length" (µs), "position" (µs), "status": "Playing|Paused|Stopped",
     "canNext", "canPrevious", "seeked": bool}

and reads one word a line from stdout, for what came over the bus:

    play pause toggle stop next previous raise      seek <µs> (relative)      setpos <µs> (absolute)
    ready NAME                  the face is up, under that name
    nompris                     PyGObject (python-gobject, Gio) is missing or the bus cannot be reached; it ends

The position between two lines is worked out from the last one and the wall clock while playing. It ends when stdin
closes (CART's player has no track any more), and the name goes with it. Python's standard library and PyGObject only.
"""
import json
import os
import sys
import time

try:
    import gi
    gi.require_version("Gio", "2.0")
    from gi.repository import Gio, GLib
except (ImportError, ValueError):
    print("nompris", flush=True)
    sys.exit(0)

PATH = "/org/mpris/MediaPlayer2"
ROOT_IF, PLAYER_IF = "org.mpris.MediaPlayer2", "org.mpris.MediaPlayer2.Player"
NAME = f"org.mpris.MediaPlayer2.zoria_cart.instance{os.getpid()}"
XML = """
<node>
  <interface name="org.mpris.MediaPlayer2">
    <method name="Raise"/>
    <method name="Quit"/>
    <property name="CanQuit" type="b" access="read"/>
    <property name="CanRaise" type="b" access="read"/>
    <property name="HasTrackList" type="b" access="read"/>
    <property name="Identity" type="s" access="read"/>
    <property name="DesktopEntry" type="s" access="read"/>
    <property name="SupportedUriSchemes" type="as" access="read"/>
    <property name="SupportedMimeTypes" type="as" access="read"/>
  </interface>
  <interface name="org.mpris.MediaPlayer2.Player">
    <method name="Next"/>
    <method name="Previous"/>
    <method name="Pause"/>
    <method name="PlayPause"/>
    <method name="Stop"/>
    <method name="Play"/>
    <method name="Seek"><arg direction="in" name="Offset" type="x"/></method>
    <method name="SetPosition"><arg direction="in" name="TrackId" type="o"/><arg direction="in" name="Position" type="x"/></method>
    <method name="OpenUri"><arg direction="in" name="Uri" type="s"/></method>
    <signal name="Seeked"><arg name="Position" type="x"/></signal>
    <property name="PlaybackStatus" type="s" access="read"/>
    <property name="Rate" type="d" access="readwrite"/>
    <property name="Metadata" type="a{sv}" access="read"/>
    <property name="Volume" type="d" access="readwrite"/>
    <property name="Position" type="x" access="read"/>
    <property name="MinimumRate" type="d" access="read"/>
    <property name="MaximumRate" type="d" access="read"/>
    <property name="CanGoNext" type="b" access="read"/>
    <property name="CanGoPrevious" type="b" access="read"/>
    <property name="CanPlay" type="b" access="read"/>
    <property name="CanPause" type="b" access="read"/>
    <property name="CanSeek" type="b" access="read"/>
    <property name="CanControl" type="b" access="read"/>
  </interface>
</node>
"""
WORDS = {"Next": "next", "Previous": "previous", "Pause": "pause", "PlayPause": "toggle", "Stop": "stop", "Play": "play", "Raise": "raise"}

state = {"title": "", "artist": "", "album": "", "path": "", "length": 0, "position": 0, "status": "Stopped",
         "canNext": False, "canPrevious": False}
at = time.monotonic()          # when state["position"] was true
conn = None


def say(word):
    print(word, flush=True)


def position():
    p = int(state.get("position") or 0)
    if state.get("status") == "Playing":
        p += int((time.monotonic() - at) * 1e6)
    n = int(state.get("length") or 0)
    return max(0, min(p, n) if n > 0 else p)


def track_id():
    return f"/org/zoria/cart/track/{abs(hash(state.get('path') or '')) % 10**12}"


def metadata():
    m = {"mpris:trackid": GLib.Variant("o", track_id()), "xesam:title": GLib.Variant("s", state.get("title") or "")}
    if state.get("artist"):
        m["xesam:artist"] = GLib.Variant("as", [state["artist"]])
    if state.get("album"):
        m["xesam:album"] = GLib.Variant("s", state["album"])
    if int(state.get("length") or 0) > 0:
        m["mpris:length"] = GLib.Variant("x", int(state["length"]))
    if state.get("path"):
        m["xesam:url"] = GLib.Variant("s", GLib.filename_to_uri(state["path"], None))
    return GLib.Variant("a{sv}", m)


def props(interface):
    if interface == ROOT_IF:
        return {"CanQuit": GLib.Variant("b", False), "CanRaise": GLib.Variant("b", True), "HasTrackList": GLib.Variant("b", False),
                "Identity": GLib.Variant("s", "CART"), "DesktopEntry": GLib.Variant("s", ""),
                "SupportedUriSchemes": GLib.Variant("as", []), "SupportedMimeTypes": GLib.Variant("as", [])}
    if interface == PLAYER_IF:
        has = bool(state.get("path"))
        return {"PlaybackStatus": GLib.Variant("s", state.get("status") or "Stopped"), "Rate": GLib.Variant("d", 1.0),
                "Metadata": metadata(), "Volume": GLib.Variant("d", 1.0), "Position": GLib.Variant("x", position()),
                "MinimumRate": GLib.Variant("d", 1.0), "MaximumRate": GLib.Variant("d", 1.0),
                "CanGoNext": GLib.Variant("b", bool(state.get("canNext"))), "CanGoPrevious": GLib.Variant("b", bool(state.get("canPrevious"))),
                "CanPlay": GLib.Variant("b", has), "CanPause": GLib.Variant("b", has), "CanSeek": GLib.Variant("b", has and int(state.get("length") or 0) > 0),
                "CanControl": GLib.Variant("b", True)}
    return {}


def on_call(_conn, _sender, _path, interface, method, params, invocation):
    if method in WORDS:
        say(WORDS[method])
    elif method == "Seek":
        say(f"seek {int(params.unpack()[0])}")
    elif method == "SetPosition":
        tid, pos = params.unpack()
        if tid == track_id():
            say(f"setpos {int(pos)}")
    elif method in ("Quit", "OpenUri"):
        pass
    else:
        invocation.return_dbus_error("org.freedesktop.DBus.Error.UnknownMethod", method)
        return
    invocation.return_value(None)


def on_get(_conn, _sender, _path, interface, name):
    return props(interface).get(name)


def on_set(_conn, _sender, _path, _interface, _name, _value):
    return True                 # Rate and Volume stay as they are


def changed(old):
    if conn is None:
        return
    new = props(PLAYER_IF)
    del new["Position"]
    diff = {k: v for k, v in new.items() if old.get(k) is None or not old[k].equal(v)}
    if diff:
        conn.emit_signal(None, PATH, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                         GLib.Variant("(sa{sv}as)", (PLAYER_IF, diff, [])))


def on_line(channel, _cond):
    global at
    line = channel.readline()
    if not line:
        loop.quit()
        return False
    try:
        new = json.loads(line)
    except ValueError:
        return True
    if not isinstance(new, dict):
        return True
    old = props(PLAYER_IF)
    seeked = bool(new.pop("seeked", False))
    state.update(new)
    at = time.monotonic()
    changed(old)
    if seeked and conn is not None:
        conn.emit_signal(None, PATH, PLAYER_IF, "Seeked", GLib.Variant("(x)", (position(),)))
    return True


def main():
    global conn, loop
    loop = GLib.MainLoop()
    try:
        conn = Gio.bus_get_sync(Gio.BusType.SESSION, None)
    except GLib.Error:
        say("nompris")
        return
    node = Gio.DBusNodeInfo.new_for_xml(XML)
    for iface in node.interfaces:
        conn.register_object(PATH, iface, on_call, on_get, on_set)

    def acquired(_c, name):
        say(f"ready {name}")

    def lost(_c, _name):
        loop.quit()

    Gio.bus_own_name_on_connection(conn, NAME, Gio.BusNameOwnerFlags.NONE, acquired, lost)
    channel = GLib.IOChannel.unix_new(sys.stdin.fileno())
    GLib.io_add_watch(channel, GLib.PRIORITY_DEFAULT, GLib.IOCondition.IN | GLib.IOCondition.HUP, on_line)
    loop.run()


if __name__ == "__main__":
    main()
