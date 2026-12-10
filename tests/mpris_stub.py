#!/usr/bin/env python3
"""A player that says which file plays and nothing else: MPRIS on the session bus as org.mpris.MediaPlayer2.stubplayer,
with xesam:url and a title but no picture (as mpv and plain players do). For the tests: tests/mpris_stub.py FILE [TITLE]"""
import sys

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

ROOT_IF, PLAYER_IF = "org.mpris.MediaPlayer2", "org.mpris.MediaPlayer2.Player"


class Stub(dbus.service.Object):
    def __init__(self, bus, path, title):
        super().__init__(bus, "/org/mpris/MediaPlayer2")
        self.props = {
            ROOT_IF: {"CanQuit": True, "CanRaise": False, "HasTrackList": False, "Identity": "Stub Player", "DesktopEntry": "stubplayer",
                      "SupportedUriSchemes": dbus.Array(["file"], signature="s"), "SupportedMimeTypes": dbus.Array(["audio/flac"], signature="s")},
            PLAYER_IF: {"PlaybackStatus": "Playing", "LoopStatus": "None", "Rate": 1.0, "Shuffle": False, "Volume": 1.0, "Position": dbus.Int64(0),
                        "MinimumRate": 1.0, "MaximumRate": 1.0, "CanGoNext": False, "CanGoPrevious": False, "CanPlay": True, "CanPause": True,
                        "CanSeek": False, "CanControl": True,
                        "Metadata": dbus.Dictionary({"mpris:trackid": dbus.ObjectPath("/org/stub/track/1"), "xesam:title": title,
                                                     "xesam:artist": dbus.Array(["Stub"], signature="s"), "xesam:url": "file://" + path,
                                                     "mpris:length": dbus.Int64(60_000_000)}, signature="sv")},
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

    @dbus.service.method(PLAYER_IF)
    def Pause(self):
        pass

    @dbus.service.method(PLAYER_IF)
    def PlayPause(self):
        pass

    @dbus.service.method(ROOT_IF)
    def Quit(self):
        loop.quit()


dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
session = dbus.SessionBus()
name = dbus.service.BusName("org.mpris.MediaPlayer2.stubplayer", session)
stub = Stub(session, sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "Stub song")
loop = GLib.MainLoop()
loop.run()
