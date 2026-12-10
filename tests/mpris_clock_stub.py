#!/usr/bin/env python3
"""A player with a running clock, for the song-clock tests: MPRIS on the session bus as org.mpris.MediaPlayer2.clockstub.
One 60-second track that never changes its title or id. It answers Position from its own clock, takes SetPosition and
Seek (and says Seeked, as the standard asks), and at the end starts over by itself without a word (repeat one).
For the test only, on org.revish.Test: Jump(seconds, announce) moves the clock, silently when announce is false: the
way a player restarts or rewinds a song without telling anyone."""
import time

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

ROOT_IF, PLAYER_IF, TEST_IF = "org.mpris.MediaPlayer2", "org.mpris.MediaPlayer2.Player", "org.revish.Test"
LENGTH = 60.0
TRACK = dbus.ObjectPath("/org/stub/track/1")


class Stub(dbus.service.Object):
    def __init__(self, bus):
        super().__init__(bus, "/org/mpris/MediaPlayer2")
        self.base, self.wall = 0.0, time.monotonic()

    def now(self):
        return (self.base + time.monotonic() - self.wall) % LENGTH          # the end wraps to the start: repeat one

    def put(self, seconds):
        self.base, self.wall = max(0.0, min(LENGTH, seconds)), time.monotonic()

    def props(self, interface):
        if interface == ROOT_IF:
            return {"CanQuit": True, "CanRaise": False, "HasTrackList": False, "Identity": "Clock Stub", "DesktopEntry": "clockstub",
                    "SupportedUriSchemes": dbus.Array([], signature="s"), "SupportedMimeTypes": dbus.Array([], signature="s")}
        if interface == PLAYER_IF:
            return {"PlaybackStatus": "Playing", "LoopStatus": "Track", "Rate": 1.0, "Shuffle": False, "Volume": 1.0,
                    "Position": dbus.Int64(int(self.now() * 1e6)), "MinimumRate": 1.0, "MaximumRate": 1.0, "CanGoNext": False,
                    "CanGoPrevious": False, "CanPlay": True, "CanPause": True, "CanSeek": True, "CanControl": True,
                    "Metadata": dbus.Dictionary({"mpris:trackid": TRACK, "xesam:title": "Same song", "xesam:artist": dbus.Array(["Stub"], signature="s"),
                                                 "mpris:length": dbus.Int64(int(LENGTH * 1e6))}, signature="sv")}
        return {}

    @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature="ss", out_signature="v")
    def Get(self, interface, name):
        return self.props(interface)[name]

    @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature="s", out_signature="a{sv}")
    def GetAll(self, interface):
        return self.props(interface)

    @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature="ssv")
    def Set(self, interface, name, value):
        pass

    @dbus.service.signal(PLAYER_IF, signature="x")
    def Seeked(self, position):
        pass

    @dbus.service.method(PLAYER_IF, in_signature="ox")
    def SetPosition(self, track, position):
        self.put(position / 1e6)
        self.Seeked(dbus.Int64(position))

    @dbus.service.method(PLAYER_IF, in_signature="x")
    def Seek(self, offset):
        self.put(self.now() + offset / 1e6)
        self.Seeked(dbus.Int64(int(self.now() * 1e6)))

    @dbus.service.method(PLAYER_IF)
    def Pause(self):
        pass

    @dbus.service.method(PLAYER_IF)
    def PlayPause(self):
        pass

    @dbus.service.method(TEST_IF, in_signature="db")
    def Jump(self, seconds, announce):
        self.put(seconds)
        if announce:
            self.Seeked(dbus.Int64(int(seconds * 1e6)))

    @dbus.service.method(TEST_IF, out_signature="d")
    def Now(self):
        return self.now()

    @dbus.service.method(ROOT_IF)
    def Quit(self):
        loop.quit()


dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
session = dbus.SessionBus()
name = dbus.service.BusName("org.mpris.MediaPlayer2.clockstub", session)
stub = Stub(session)
loop = GLib.MainLoop()
loop.run()
