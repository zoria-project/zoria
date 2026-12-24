// Penguins.qml: WPenguins on the windows (ROADMAP 245). The program (vendor/wpenguins, bin/zoria-wpenguins --keeper) draws
// them on a surface of its own that takes no clicks, asks the compositor where the windows are, and sits down on battery.
// This starts it while Config.penguins is on, and tells it how many, in which colours, and when nobody would see them.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string program: Quickshell.shellPath("bin/zoria-wpenguins")
    property bool built: false
    property int fell: 0                               // how often it ended by itself: after three it is let be
    readonly property bool wanted: Settings.loaded && Compositor.nativeSession && built && Config.penguins && fell < 3
    readonly property bool out: keeper.running

    // four presets have penguins of their own; the others the plain ones, under an umbrella in the preset's accent
    readonly property var own: ["GHOST", "REDLINE", "SACCHARIN", "CIRRUS"]
    function hex(c) { return "#" + [c.r, c.g, c.b].map(x => Math.round(x * 255).toString(16).padStart(2, "0")).join("") }
    readonly property string colours: own.indexOf(Config.presetName) >= 0 ? Config.presetName.toLowerCase()
        : "R=" + hex(Theme.accent) + ",P=" + hex(Qt.tint(Theme.accent, "#99ffffff"))
    readonly property var how: ({ args: ["-n", String(Config.penguinCount), "--colours", colours], still: Config.reducedMotion, hidden: ShellLock.locked })

    function tell() { if (keeper.running) keeper.write(JSON.stringify(how) + "\n") }
    function toggle() { Settings.setConfig("penguins", !Config.penguins) }
    function report() { return JSON.stringify({ on: Config.penguins, built: built, out: out, fell: fell, how: how }) }
    onHowChanged: tell()
    onWantedChanged: keeper.running = wanted
    Connections { target: Config; function onPenguinsChanged() { root.fell = 0 } }

    Process {
        id: keeper
        command: [root.program, "--keeper", ...root.how.args]
        stdinEnabled: true
        onStarted: root.tell()
        onExited: code => {
            if (!root.wanted) return
            if (code === 0) Settings.setConfig("penguins", false)      // called in by hand: wpenguins --stop
            else if (code !== 4) { root.fell++; again.restart() }      // 4: another shell keeps them now
        }
    }
    Timer { id: again; interval: 1000 * Math.max(1, root.fell); onTriggered: if (root.wanted) keeper.running = true }

    Process { id: probe; running: true; command: ["sh", "-c", "[ -x \"$1\" ]", "sh", root.program]; onExited: code => root.built = code === 0 }
}
