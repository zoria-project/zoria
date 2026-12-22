// Downloads.qml — SIPHON from the shell's side. SIPHON is a program of its own since 2026-12-22 (~/Projects/siphon, built
// here as bin/zoria-siphon, `app.sh siphon`): its window, its queue and its downloaders are there, and they go on when the
// shell reloads. The shell reads the queue from the small file it keeps while it runs ($XDG_RUNTIME_DIR/siphon.json) for the
// bar, CART, PATCHBAY and ZORIAFS, and hands it links, clicks and what another program (TRAWL) says of its own downloads.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    // { id, key, url, mode, tool, title, pct, speed, eta, size, status: queued|running|stopping|done|failed|cancelled, file, part, said }
    property var jobs: []
    property int pid: 0
    readonly property int runningCount: jobs.filter(j => isActive(j)).length
    readonly property int queuedCount: jobs.filter(j => j.status === "queued").length
    function isActive(j) { return j.status === "running" || j.status === "stopping" }
    function pending(j) { return isActive(j) || j.status === "queued" }
    signal ended(string status)       // done | failed (services/Cables.qml)

    property bool looked: false       // what was over before the shell looked for the first time is not news
    function take(now) {
        const before = {}
        if (now.pid === pid) for (const j of jobs) before[j.id] = j.status
        const over = (now.jobs || []).filter(j => (j.status === "done" || j.status === "failed") && before[j.id] !== j.status)
        const news = looked
        looked = true
        pid = now.pid || 0
        jobs = now.jobs || []
        if (news) for (const j of over) ended(j.status)
    }
    FileView {
        id: file
        path: (Quickshell.env("XDG_RUNTIME_DIR") || "/nonexistent") + "/siphon.json"
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: {
            let o = null
            try { o = JSON.parse(text()) } catch (e) { return }
            root.take(o)
            if (o.pid > 0 && !alive.running) { alive.pid = o.pid; alive.running = true }
        }
        onLoadFailed: root.take({})
    }
    Timer { interval: 3000; repeat: true; running: root.pid > 0; onTriggered: file.reload() }   // a change the watch missed, or a crash
    Process {                         // a file left by one that crashed says nothing about now
        id: alive
        property int pid: 0
        command: ["test", "-d", "/proc/" + pid]
        onExited: code => { if (code !== 0 && root.pid === pid) root.take({}) }
    }

    // One thing at a time, in the order they were said. The first may start SIPHON, which is not the shell's child.
    property var orders: []
    function hand(o) { orders = orders.concat([JSON.stringify(o)]); next() }
    function next() {
        if (carrier.running || !orders.length) return
        carrier.load = orders[0]
        orders = orders.slice(1)
        carrier.running = true
    }
    Process {
        id: carrier
        property string load: ""
        command: ["sh", Quickshell.shellPath("scripts/app.sh"), "siphon", "--do"]
        stdinEnabled: true
        onStarted: { write(load); stdinEnabled = false }
        onExited: { stdinEnabled = true; Qt.callLater(root.next) }
    }

    function add(url, mode, from, to) {
        url = String(url || "").trim()
        if (!/^(https?|ftp|magnet):/i.test(url)) return false
        hand({ do: "add", url: url, mode: mode || "auto", from: from === undefined ? "" : String(from), to: to === undefined ? "" : String(to) })
        return true
    }
    function prepare(url) { Panels.run("dl", [String(url)]) }        // its window, the link filled in and not fetched yet
    function cancel(j) { hand({ do: "cancel", id: j.id }) }
    function retry(j) { hand({ do: "retry", id: j.id }) }
    function forget(j) { hand({ do: "forget", id: j.id }) }
    function clearFinished() { hand({ do: "clear" }) }
    // A download another program runs and reports here (TRAWL's, over IPC: download report …): listed with the others.
    function report(key, title, url, pct, size, status, file) {
        hand({ do: "report", key: key, title: title, url: url, pct: pct, size: size, status: status, file: file })
    }

    // The folder and how many at once were the shell's settings: SIPHON takes them over once, before its first start.
    Process {
        running: true
        command: ["sh", "-c", '[ -x "$1" ] && [ ! -e "${XDG_CONFIG_HOME:-$HOME/.config}/siphon/siphon.json" ]', "sh", Quickshell.shellPath("bin/zoria-siphon")]
        onExited: code => { if (code === 0) root.hand({ do: "set", dir: "~/" + Config.downloadDir, parallel: Config.downloadParallel }) }
    }
}
