// Lock.qml — what the ZORIA lock screen is allowed to show.
//
// kscreenlocker runs in its own process and can reach nothing of this shell, so the shell
// leaves a small file next to the lock screen QML (extras/lockscreen/lock.json, reached
// through the shadow package) and the greeter polls it while the screen is up.
// Only what you switch on in TUNER → LOCK ends up there — and never the text of a
// notification, at most how many are waiting.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string home: Quickshell.env("HOME") || "~"
    // Write into OUR OWN directory — the one install-lockscreen.sh symlinks into Plasma's
    // shell package. Never write through that symlink: FileView creates missing parents,
    // and a half-made ~/.local/share/plasma/shells/org.kde.plasma.desktop shadows the
    // system package and leaves the desktop with no wallpaper and no mouse at all.
    // zoria-extras since the rename; a lock screen installed before it lives on in gits-unix-extras
    readonly property string config: Quickshell.env("XDG_CONFIG_HOME") || (home + "/.config")
    property string dir: config + "/zoria-extras/lockscreen"
    Process {
        running: true
        command: ["sh", "-c", "[ -d \"$1/zoria-extras/lockscreen\" ] || [ ! -d \"$1/gits-unix-extras/lockscreen\" ] || echo old", "sh", root.config]
        stdout: StdioCollector { onStreamFinished: if (text.trim() === "old") { root.dir = root.config + "/gits-unix-extras/lockscreen"; if (!Compositor.nativeSession) { check.running = false; check.running = true } } }
    }
    property bool installed: false

    readonly property var payload: ({
        colors: Config.lockFollowTheme ? {
            bg: String(Theme.bg), fg: String(Theme.fg), fgDim: String(Theme.fgDim),
            fgFaint: String(Theme.fgFaint), line: String(Theme.line),
            critical: String(Theme.critical), amber: String(Theme.amber)
        } : null,
        font: Config.lockFollowTheme ? Theme.font : "",
        fontDisplay: Config.lockFollowTheme ? Theme.fontDisplay : "",
        media: Config.lockShowMedia && Media.hasPlayer && Media.title !== ""
            ? { title: Media.title, artist: Media.artist, playing: Media.playing } : null,
        battery: Config.lockShowBattery ? { pct: SysMon.batPct, charging: SysMon.batStatus === "Charging" } : null,
        notifs: Config.lockShowNotifCount ? Notifs.history.length : 0,
        layout: Config.lockShowLayout ? Kbd.current : ""
    })

    onPayloadChanged: if (installed) writeTimer.restart()

    Timer {
        id: writeTimer
        interval: 1500
        onTriggered: if (root.installed) file.setText(JSON.stringify(root.payload, null, 1) + "\n")
    }
    FileView {
        id: file
        path: root.dir + "/lock.json"
        printErrors: false
    }

    // only write when the lock screen is actually installed — no directory is ever created
    Process {
        id: check
        running: !Compositor.nativeSession
        command: ["sh", "-c", "[ -d \"$1\" ] && echo yes || echo no", "sh", root.dir]
        stdout: StdioCollector {
            onStreamFinished: {
                root.installed = text.trim() === "yes"
                if (root.installed) writeTimer.restart()
            }
        }
    }
}
