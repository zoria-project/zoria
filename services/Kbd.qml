// Kbd.qml — KDE keyboard layout (scripts/kbd.sh), reactive through dbus-monitor.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Hyprland
import qs.config

Singleton {
    id: root
    property var layouts: []
    property int layoutIndex: 0
    readonly property string current: layouts.length > layoutIndex ? layouts[layoutIndex] : ""

    function refresh() { if (!stateProc.running) stateProc.running = true }
    function next() { Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/kbd.sh"), "next"]); later.restart() }

    Process {
        id: stateProc
        command: ["sh", Quickshell.shellPath("scripts/kbd.sh"), "state"]
        stdout: StdioCollector {
            onStreamFinished: {
                for (const line of text.split("\n")) {
                    const p = line.trim().split(/\s+/)
                    if (p[0] === "IDX") root.layoutIndex = Number(p[1]) || 0
                    if (p[0] === "LAYOUTS") root.layouts = p.slice(1).filter(s => s !== "")
                }
            }
        }
    }

    Process {
        id: monitor
        running: !Compositor.nativeSession
        command: ["dbus-monitor", "--session", "type='signal',interface='org.kde.KeyboardLayouts'"]
        stdout: SplitParser {
            onRead: data => { if (data.indexOf("member=") >= 0) later.restart() }
        }
        onExited: if (!Compositor.nativeSession) restartMonitor.start()
    }

    // Hyprland says when the layout changes (activelayout): no polling there. Wayfire and labwc have no such event, so
    // the layout is read every 5 s, and only while something shows it (the bar's keyboard module, the lock screen).
    // Each read starts a Python (~30 ms of CPU): every 2 s round the clock was a constant small load for nothing.
    readonly property bool wanted: Config.barHas("kbd") || Config.lockShowLayout
    Connections {
        target: Compositor.hyprland ? Hyprland : null
        function onRawEvent(event) { if (event.name === "activelayout" || event.name === "configreloaded") later.restart() }
    }
    Timer { id: later; interval: 150; onTriggered: root.refresh() }
    Timer { id: restartMonitor; interval: 5000; onTriggered: monitor.running = true }
    Timer { interval: 5000; running: Compositor.nativeSession && !Compositor.hyprland && root.wanted; repeat: true; onTriggered: root.refresh() }
    onWantedChanged: if (wanted) refresh()
    Component.onCompleted: refresh()
}
