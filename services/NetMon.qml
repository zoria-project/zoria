// NetMon.qml — live traffic per interface (scripts/netmon.sh, 1 s while the panel is open)
// and a background upload alert based on SysMon's totals (always on, Config.netAlertMbps).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    property bool active: Panels.isOpen("net") && !Panels.hosted("net")       // hosted: the application reads it itself
    property var ifaces: []           // [{ name, type, state, signal, rx, tx, rxRate, txRate, rxHist, txHist, peakRx, peakTx }]
    property var procs: []            // [{ name, conns }]
    property var addrs: ({})          // iface -> "addr addr"
    property string gateway: ""
    property string dns: ""
    property bool showVirtual: false
    readonly property int histLen: 120
    property int tick: 0

    property var _prev: ({})          // name -> { rx, tx, t, rxHist, txHist, peakRx, peakTx }

    function rate(b) {
        const bits = b * 8
        return bits >= 1e9 ? (bits / 1e9).toFixed(2) + " Gb/s" : bits >= 1e6 ? (bits / 1e6).toFixed(1) + " Mb/s"
             : bits >= 1e3 ? (bits / 1e3).toFixed(0) + " kb/s" : bits.toFixed(0) + " b/s"
    }
    function bytes(b) {
        const u = ["B", "K", "M", "G", "T"]
        let i = 0
        while (b >= 1024 && i < u.length - 1) { b /= 1024; i++ }
        return (i === 0 ? b.toFixed(0) : b.toFixed(1)) + u[i]
    }

    function parse(text) {
        const now = Date.now()
        const list = []
        const procs = []
        const addrs = {}
        let gotInfo = false
        for (const line of text.split("\n")) {
            const p = line.trim().split(/\s+/)
            if (p[0] === "IF" && p.length >= 7) {
                const name = p[1], rx = Number(p[2]), tx = Number(p[3])
                const prev = _prev[name] || { rx: rx, tx: tx, t: now, rxHist: [], txHist: [], peakRx: 0, peakTx: 0 }
                const dt = Math.max(0.001, (now - prev.t) / 1000)
                const rxRate = Math.max(0, (rx - prev.rx) / dt), txRate = Math.max(0, (tx - prev.tx) / dt)
                const cur = {
                    name: name, state: p[4], type: p[5], signal: p[6] === "-" ? -1 : Number(p[6]),
                    rx: rx, tx: tx, rxRate: rxRate, txRate: txRate,
                    rxHist: prev.rxHist.concat([rxRate]).slice(-histLen),
                    txHist: prev.txHist.concat([txRate]).slice(-histLen),
                    peakRx: Math.max(prev.peakRx, rxRate), peakTx: Math.max(prev.peakTx, txRate), t: now
                }
                _prev[name] = cur
                list.push(cur)
            } else if (p[0] === "PROC" && p.length >= 3) {
                procs.push({ conns: Number(p[1]), name: p.slice(2).join(" ") })
            } else if (p[0] === "ADDR" && p.length >= 2) {
                gotInfo = true
                addrs[p[1]] = p.slice(2).join("  ")
            } else if (p[0] === "GW") {
                gateway = p.slice(1).join(" via ")
            } else if (p[0] === "DNS") {
                dns = p.slice(1).join(" ")
            }
        }
        // active first, then by traffic
        list.sort((a, b) => (b.state === "up") - (a.state === "up") || (b.rxRate + b.txRate) - (a.rxRate + a.txRate) || a.name.localeCompare(b.name))
        ifaces = list
        // the process list only comes with every third sample
        if (text.indexOf("PROC") >= 0 || tick % 3 === 1) root.procs = procs
        if (gotInfo) root.addrs = addrs
    }

    property bool infoPending: true

    Process {
        id: proc
        stdout: StdioCollector { onStreamFinished: root.parse(text) }
    }
    Timer {
        interval: 1000
        repeat: true
        running: root.active
        triggeredOnStart: true
        onTriggered: {
            if (proc.running) return
            root.tick++
            const args = ["sh", Quickshell.shellPath("scripts/netmon.sh")]
            if (root.infoPending || root.tick % 30 === 1) { args.push("info"); root.infoPending = false }
            if (root.tick % 3 === 1) args.push("procs")
            proc.command = args
            proc.running = true
        }
    }
    onActiveChanged: if (active) infoPending = true

    // ---------------------------------------------------------------- upload alert
    property int overCount: 0
    property real lastAlert: 0
    Connections {
        target: Panels.hostKey === "" ? SysMon : null          // the shell's alone: an application would warn a second time
        function onTxRateChanged() {
            if (!(Config.netAlertMbps > 0)) return
            const mbps = SysMon.txRate * 8 / 1e6
            root.overCount = mbps > Config.netAlertMbps ? root.overCount + 1 : 0
            // SysMon samples every 2 s: ~10 s above the limit, at most one alert per 5 minutes
            if (root.overCount >= 5 && Date.now() - root.lastAlert > 300000) {
                root.lastAlert = Date.now()
                Quickshell.execDetached(["notify-send", "-a", "ZORIA", "-u", "critical", "-i", "network-transmit",
                    "UPLOAD // " + mbps.toFixed(1) + " Mb/s", "sustained upload above " + Config.netAlertMbps + " Mb/s — open NET MONITOR to see who"])
            }
        }
    }
}
