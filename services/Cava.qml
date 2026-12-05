// Cava.qml — spectrum data from cava (raw ascii mode, scripts/cava.conf).
// Runs only while something plays, so it costs nothing when idle.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    property bool available: true
    property var values: []         // 0..1 per bar
    property var peaks: []          // falling peak markers
    property real bass: 0           // average of the lowest bars
    property real energy: 0         // average of all bars
    property bool hit: false        // bass transient (for glitch effects)
    property int frame: 0

    readonly property bool active: Config.visualizer && available && Media.playing && !Debug.off("cava")

    property real _bassAvg: 0

    Process {
        id: proc
        running: root.active
        command: ["sh", Quickshell.shellPath("scripts/cava.sh")]
        stdout: SplitParser {
            onRead: data => {
                if (data.indexOf("NOCAVA") === 0) { root.available = false; return }
                const raw = data.split(";")
                const v = []
                for (let i = 0; i < raw.length; i++) if (raw[i] !== "") v.push(Math.min(1, Number(raw[i]) / 1000))
                if (v.length === 0) return

                const pk = root.peaks.length === v.length ? root.peaks.slice() : v.slice()
                for (let i = 0; i < v.length; i++) pk[i] = Math.max(v[i], pk[i] - 0.018)

                let b = 0
                const nb = Math.max(1, Math.floor(v.length / 10))
                for (let i = 0; i < nb; i++) b += v[i]
                b /= nb
                let e = 0
                for (let i = 0; i < v.length; i++) e += v[i]
                e /= v.length

                root.hit = b > 0.55 && b > root._bassAvg * 1.35
                root._bassAvg = root._bassAvg * 0.9 + b * 0.1
                root.bass = b
                root.energy = e
                root.peaks = pk
                root.values = v
                root.frame++
            }
        }
        onRunningChanged: if (!running) { root.values = []; root.peaks = []; root.bass = 0; root.energy = 0 }
    }
}
