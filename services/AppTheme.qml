// AppTheme.qml — the live look, for ZORIA's own apps (DRAGNET, INDEX, the music player): every colour and font of the theme as JSON in
// $XDG_STATE_HOME/zoria/app-theme.json, written again whenever a preset, a colour pack or the wallpaper's palette
// changes it. The apps read it when they start and watch it, so they change with the desktop (tools/apps/apptheme.hpp).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string dir: (Quickshell.env("XDG_STATE_HOME") || (Quickshell.env("HOME") + "/.local/state")) + "/zoria"
    readonly property string path: dir + "/app-theme.json"

    function hex(c) {
        return "#" + [c.r, c.g, c.b].map(v => Math.round(v * 255).toString(16).padStart(2, "0")).join("")
    }
    function lum(c) { return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b }

    readonly property string json: JSON.stringify({
        preset: Config.presetName,
        dark: lum(Theme.bg) < 0.5,
        bg: hex(Theme.bg), bgAlt: hex(Theme.bgAlt), bgRaised: hex(Theme.bgRaised), surface: hex(Theme.surface),
        fg: hex(Theme.fg), fgDim: hex(Theme.fgDim), fgFaint: hex(Theme.fgFaint),
        line: hex(Theme.line), lineDim: hex(Theme.lineDim),
        accent: hex(Theme.accent), onAccent: hex(Theme.onAccent), critical: hex(Theme.critical), amber: hex(Theme.amber), live: hex(Theme.live),
        font: Theme.font, fontDisplay: Theme.fontDisplay, fontSmall: Theme.fontSmall, fontNormal: Theme.fontNormal, fontLarge: Theme.fontLarge,
        radius: Theme.radius, gap: Theme.gap, pad: Theme.pad, surfaceStyle: Config.surfaceStyle,
        uiScale: Config.uiScale, iconStyle: Config.iconStyle, iconTheme: Config.shellIconTheme,
        picture: Avatar.path                          // yours, for whom zoria-portal asks you to show it (Account)
    }, null, 1)

    // one write after a burst of changes (a preset sets dozens of values)
    onJsonChanged: later.restart()
    Timer { id: later; interval: 400; onTriggered: root.write() }
    function write() {
        if (!Settings.loaded) { later.restart(); return }
        mkdir.running = true
    }
    Process {
        id: mkdir
        command: ["mkdir", "-p", root.dir]
        onExited: writer.setText(root.json + "\n")
    }
    FileView { id: writer; path: root.path; printErrors: false }
    Component.onCompleted: later.restart()
}
