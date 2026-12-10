// SysMon.qml — resource usage from /proc and /sys (scripts/sysmon.sh): every 2 s while shown, every 15 s otherwise; the
// upload alert alone reads /proc/net/dev itself every 2 s, without starting a process (ROADMAP 36).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    property real cpu: 0
    property real mem: 0
    property real memUsed: 0       // bytes
    property real memTotal: 0
    property real swap: 0
    property real swapUsed: 0
    property real swapTotal: 0
    property real disk: 0
    property real diskUsed: 0
    property real diskTotal: 0
    property real rxRate: 0        // bytes/s
    property real txRate: 0
    property real temp: 0          // °C
    property real gpu: -1          // 0..1, -1 = unavailable
    property string load: "-"
    property real uptime: 0        // s
    property int batPct: -1        // -1 = no battery
    property string batStatus: ""

    property var cpuHist: []
    property var memHist: []
    property var rxHist: []
    property var txHist: []
    readonly property int histLen: 60

    property var _prevCpu: null
    property var _prevNet: null

    function _push(arr, v) {
        const a = arr.slice()
        a.push(v)
        while (a.length > histLen) a.shift()
        return a
    }

    function fmtBytes(b) {
        const u = ["B", "K", "M", "G", "T"]
        let i = 0
        let v = Math.max(0, b)
        while (v >= 1024 && i < u.length - 1) { v /= 1024; i++ }
        return (v >= 100 || i === 0 ? v.toFixed(0) : v.toFixed(1)) + u[i]
    }

    function fmtUptime(s) {
        const d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), m = Math.floor(s % 3600 / 60)
        return (d > 0 ? d + "d " : "") + h + "h " + m + "m"
    }

    function parse(text) {
        const now = Date.now()
        const kv = {}
        for (const line of text.trim().split("\n")) {
            const p = line.trim().split(/\s+/)
            kv[p[0]] = p.slice(1)
        }

        if (kv.cpu) {
            const n = kv.cpu.map(Number)
            const idle = n[3] + (n[4] || 0)
            const total = n.reduce((a, b) => a + b, 0)
            if (_prevCpu) {
                const dt = total - _prevCpu.total
                cpu = dt > 0 ? Math.max(0, (dt - (idle - _prevCpu.idle)) / dt) : 0
                cpuHist = _push(cpuHist, cpu)
            }
            _prevCpu = { idle: idle, total: total }
        }
        if (kv.MemTotal && kv.MemAvailable) {
            memTotal = Number(kv.MemTotal[0]) * 1024
            memUsed = memTotal - Number(kv.MemAvailable[0]) * 1024
            mem = memTotal > 0 ? memUsed / memTotal : 0
            memHist = _push(memHist, mem)
        }
        if (kv.SwapTotal && kv.SwapFree) {
            swapTotal = Number(kv.SwapTotal[0]) * 1024
            swapUsed = swapTotal - Number(kv.SwapFree[0]) * 1024
            swap = swapTotal > 0 ? swapUsed / swapTotal : 0
        }
        if (kv.DISK) {
            diskTotal = Number(kv.DISK[0])
            diskUsed = Number(kv.DISK[1])
            disk = diskTotal > 0 ? diskUsed / diskTotal : 0
        }
        if (kv.NET) {
            const rx = Number(kv.NET[0]), tx = Number(kv.NET[1])
            if (_prevNet) {
                const dt = (now - _prevNet.t) / 1000
                if (dt > 0) {
                    rxRate = Math.max(0, (rx - _prevNet.rx) / dt)
                    txRate = Math.max(0, (tx - _prevNet.tx) / dt)
                    rxHist = _push(rxHist, rxRate)
                    txHist = _push(txHist, txRate)
                }
            }
            _prevNet = { rx: rx, tx: tx, t: now }
        }
        if (kv.TEMP) temp = Number(kv.TEMP[0]) / 1000
        if (kv.GPU) gpu = Math.max(0, Math.min(1, Number(kv.GPU[0]) / 100))
        if (kv.LOAD) load = kv.LOAD.join(" ")
        if (kv.UP) uptime = Number(kv.UP[0])
        if (kv.BAT) { batPct = Number(kv.BAT[0]); batStatus = kv.BAT[1] || "" }
    }

    // How often to read: every 2 s while something on screen shows these numbers live (CONTROL, the admin panel, the bar's
    // load chips, the dock's meters, a desktop widget), every 15 s otherwise, for the battery and the heat. Each read starts a shell and a
    // few tools (~30 ms of CPU); at 2 s round the clock that is a core's 1.5 %. The upload alert (on by default) kept it
    // at 2 s for everyone: it needs only the network's byte counts, read below straight from /proc (ROADMAP 36).
    readonly property bool live: Ui.sidebar || Ui.admin || Ui.popup === "battery"
        || Config.barHas("cpu") || Config.barHas("mem") || Config.barHas("gpu") || Config.barHas("temp")
        || (Config.dockTiles && Config.dockStyle === "nextstep")
        || DeskWidgets.wantsNumbers      // a graph or system widget on the desktop
    readonly property bool netWatch: Config.netAlertMbps > 0 && !live
    FileView { id: netDev; path: "/proc/net/dev"; blockLoading: true; printErrors: false }
    property int netReads: 0                   // counts that came through that way (tests)
    function netSample(text) {
        let rx = 0, tx = 0, seen = 0
        for (const line of String(text).split("\n").slice(2)) {
            const p = line.trim().split(/[:\s]+/)
            if (p.length < 10 || p[0] === "lo") continue
            rx += Number(p[1]) || 0
            tx += Number(p[9]) || 0
            seen++
        }
        if (seen === 0) return
        netReads++
        parse("NET " + rx + " " + tx)
    }
    Timer {
        interval: 2000
        running: root.netWatch && !Debug.off("sysmon")
        repeat: true
        triggeredOnStart: true
        onTriggered: { netDev.reload(); root.netSample(netDev.text()) }
    }
    // The GPU is read only when something shows it: on a laptop with two GPUs, asking the discrete one wakes it.
    readonly property bool gpuWanted: Config.barHas("gpu") || Ui.admin
    readonly property int interval: live ? 2000 : 15000
    onLiveChanged: if (live && !proc.running && !Debug.off("sysmon")) proc.running = true      // fresh numbers when they appear

    Process {
        id: proc
        command: ["sh", Quickshell.shellPath("scripts/sysmon.sh"), root.gpuWanted ? "gpu" : ""]
        stdout: StdioCollector {
            onStreamFinished: root.parse(text)
        }
    }

    Timer {
        interval: root.interval
        running: !Debug.off("sysmon")
        repeat: true
        triggeredOnStart: true
        onTriggered: if (!proc.running) proc.running = true
    }
}
