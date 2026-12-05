// Diag.qml — health snapshot (revish-helper diag) every 2 s while admin → DIAGNOSTICS is shown.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root

    readonly property bool active: Ui.admin && Admin.pane.key === "diag"
    property var snapshot: null
    property var tempHist: []     // hottest sensor
    property var cpuHist: []
    property var gpuHist: []
    readonly property int histLen: 90

    function push(arr, v) { const a = arr.concat([v]); while (a.length > histLen) a.shift(); return a }

    Process {
        id: proc
        command: [Quickshell.shellPath("bin/revish-helper"), "diag"]
        stdout: StdioCollector {
            onStreamFinished: {
                let d = null
                try { d = JSON.parse(text) } catch (e) { return }
                root.snapshot = d
                const hot = d.temps.reduce((m, t) => Math.max(m, t.c), 0)
                root.tempHist = root.push(root.tempHist, hot)
                const cores = d.cpu.cores
                root.cpuHist = root.push(root.cpuHist, cores.length ? cores.reduce((s, c) => s + c.use, 0) / cores.length : 0)
                if (d.gpus.length) root.gpuHist = root.push(root.gpuHist, d.gpus[0].use || 0)
            }
        }
    }
    Timer {
        interval: 2000
        repeat: true
        running: root.active
        triggeredOnStart: true
        onTriggered: if (!proc.running) proc.running = true
    }
}
