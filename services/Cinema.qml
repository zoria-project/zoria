// Cinema.qml — SEANS: one switch that turns the desktop into a cinema and puts it back.
//
//   DND on · CRT off · dock hidden · bar stops fading · night light off · machine stays awake
//
// Everything it changes is remembered first, so leaving the mode restores exactly what you had
// (including things you changed yourself while the shell was running).
pragma Singleton
import QtQuick
import Quickshell
import qs.config

Singleton {
    id: root

    property bool active: false
    property var saved: ({})
    property bool tookSleepLock: false

    function toggle() { setActive(!active) }

    function setActive(on) {
        if (on === active) return
        if (on) {
            saved = {
                dnd: Notifs.dnd,
                crt: Config.crtEffects,
                idleFade: Config.idleFadeSeconds,
                dock: Config.dockVisibility,
                night: Display.night,
                osd: Config.osdEnabled
            }
            Notifs.dnd = true
            Config.crtEffects = false
            Config.idleFadeSeconds = 10          // bar and dock fade away quickly
            Config.dockVisibility = "autohide"
            Config.osdEnabled = false
            if (Display.night) Display.toggleNight()
            if (!SleepLock.active) { SleepLock.setActive(true); tookSleepLock = true }
            active = true
            notify("SEANS", "cinema mode on · notifications off, panels out of the way")
        } else {
            Notifs.dnd = !!saved.dnd
            Config.crtEffects = saved.crt !== undefined ? saved.crt : true
            Config.idleFadeSeconds = saved.idleFade !== undefined ? saved.idleFade : 120
            Config.dockVisibility = saved.dock || "autohide"
            Config.osdEnabled = saved.osd !== undefined ? saved.osd : true
            if (saved.night && !Display.night) Display.toggleNight()
            if (tookSleepLock) { SleepLock.setActive(false); tookSleepLock = false }
            active = false
            notify("SEANS", "back to normal")
        }
    }

    function notify(title, body) {
        Quickshell.execDetached(["notify-send", "-a", "ReviSH", "-i", "video-display", title, body])
    }
}
