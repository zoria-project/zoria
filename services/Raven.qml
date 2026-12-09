// Raven.qml — RAVEN (Rapid, Autonomous, Verified Exchange over Networks; ROADMAP 27): the shell's side of
// bin/revish-raven. Files go to another computer on the same network and come from one; nothing leaves the network and
// nothing arrives unasked. The engine (tools/apps/raven.cpp) finds the other computers, speaks TLS with them and checks
// what arrives; here its events become what the panel shows and what waits for a click: an offer (ACCEPT / REFUSE),
// and, the first time two computers meet, the six digits both screens show.
// It listens only while it is switched on (Config.ravenOn): off, no port is open and nobody on the network sees you.
// (No curly brace above the pragma: Quickshell stops looking for it at the first one.)
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    readonly property string program: Quickshell.shellPath("bin/revish-raven")
    readonly property string home: Quickshell.env("HOME") || ""
    function expand(p) { return String(p).replace(/^~(?=\/|$)/, home) }
    readonly property string dir: expand(Config.ravenDir || "~/Downloads/RAVEN")

    property bool running: false
    property var me: null              // {id, name, fp, port, dir}
    property var peers: []             // {id, name, addr, port, fp, known}: who is on the network now
    property var offers: []            // {id, from, fp, known, code, files, total, addr}: waiting for ACCEPT or REFUSE
    property var confirms: []          // {id, to, fp, code}: your own sending to a device not met before, waiting for the digits
    property var transfers: []         // {id, way, done, total, state: going | done | failed, label, paths, text}
    property var pending: []           // files chosen with "Send with RAVEN…", waiting for a device to be picked
    property string lastError: ""

    function command(o) { if (proc.running) proc.write(JSON.stringify(o) + "\n") }
    function start() {
        if (proc.running) return
        const args = [program, "serve", "--dir", dir]
        if (Config.ravenName !== "") args.push("--name", Config.ravenName)
        // a test session speaks only to this machine, on a port of its own
        if (Quickshell.env("REVISH_TEST") === "1") args.push("--bind", "127.0.0.1", "--discover", Quickshell.env("REVISH_RAVEN_DISCOVER") || "127.255.255.255:47799",
                                                             "--port", Quickshell.env("REVISH_RAVEN_PORT") || "47790")
        proc.command = args
        proc.running = true
    }
    function stop() { if (proc.running) command({ cmd: "quit" }) }
    readonly property bool wanted: Config.ravenOn
    onWantedChanged: if (wanted) start(); else stop()
    Component.onCompleted: if (wanted) start()

    // ---- sending
    function offer(paths) {                                   // from a right click: the panel asks to whom
        pending = (paths || []).map(String).filter(p => p !== "")
        Panels.setOpen("raven", true)
        if (!Config.ravenOn) lastError = "RAVEN is switched off: switch it on to see the other computers"
    }
    // one more file for the next sendTo, without opening the panel (INDEX and scripts: several files, one sending;
    // one call a file, since qs ipc splits an argument at commas)
    function add(path) { const p = String(path || ""); if (p !== "" && pending.indexOf(p) < 0) pending = pending.concat([p]) }
    function sendTo(peerId) {
        if (pending.length === 0) return
        command({ cmd: "send", to: peerId, paths: pending })
        pending = []
    }
    function accept(id) { command({ cmd: "accept", id: id }); offers = offers.filter(o => o.id !== id) }
    function refuse(id) { command({ cmd: "refuse", id: id }); offers = offers.filter(o => o.id !== id) }
    function proceed(id) { command({ cmd: "proceed", id: id }); confirms = confirms.filter(c => c.id !== id) }
    function cancel(id) { command({ cmd: "cancel", id: id }); confirms = confirms.filter(c => c.id !== id); note(id, { state: "failed", text: "not sent" }) }
    function forget(fp) { command({ cmd: "forget", fp: fp }); peers = peers.map(p => p.fp === fp ? Object.assign({}, p, { known: false }) : p) }
    function openInbox() { Quickshell.execDetached(["sh", "-c", 'mkdir -p "$1" && exec sh "$2" --fm "$3" "$1"', "sh", dir, Quickshell.shellPath("scripts/open-folder.sh"), Config.fileManager]) }
    function sizeText(n) { return n >= 1073741824 ? (n / 1073741824).toFixed(1) + " GB" : n >= 1048576 ? (n / 1048576).toFixed(1) + " MB" : n >= 1024 ? Math.round(n / 1024) + " kB" : n + " B" }

    function note(id, change) {
        const i = transfers.findIndex(t => t.id === id)
        const l = transfers.slice()
        if (i >= 0) l[i] = Object.assign({}, l[i], change); else l.push(Object.assign({ id: id, way: "", done: 0, total: 0, state: "going", label: "", paths: [], text: "" }, change))
        transfers = l.slice(-30)
    }
    function handle(line) {
        let e
        try { e = JSON.parse(line) } catch (err) { return false }
        if (!e || !e.ev) return false
        switch (e.ev) {
        case "hello": me = e; running = e.ok !== false; lastError = ""; break
        case "peer": peers = peers.filter(p => p.id !== e.id).concat([e]).sort((a, b) => String(a.name).localeCompare(String(b.name))); break
        case "gone": peers = peers.filter(p => p.id !== e.id); break
        case "offer":
            offers = offers.filter(o => o.id !== e.id).concat([e])
            note(e.id, { way: "in", total: e.total || 0, label: (e.files || []).map(f => f.name).join(", ") + " from " + e.from })
            Panels.setOpen("raven", true)                    // someone is asking: it is shown, not hidden in a tray
            Quickshell.execDetached(["notify-send", "-a", "RAVEN", "-i", "document-send", e.from + " wants to send you " + ((e.files || []).length === 1 ? e.files[0].name : (e.files || []).length + " files"),
                                     sizeText(e.total || 0) + (e.known ? "" : " · a device you have not met: compare the digits " + e.code) + ". Accept or refuse in RAVEN."])
            break
        case "confirm": confirms = confirms.filter(c => c.id !== e.id).concat([e]); note(e.id, { way: "out", label: "to " + e.to }); Panels.setOpen("raven", true); break
        case "progress": note(e.id, { way: e.way, done: e.done || 0, total: e.total || 0 }); break
        case "done":
            note(e.id, { way: e.way, state: "done", paths: e.paths || [], label: (e.paths || []).map(p => String(p).split("/").pop()).join(", ") + (e.way === "in" ? " from " + e.from : " to " + e.to) })
            if (e.way === "in") Quickshell.execDetached(["notify-send", "-a", "RAVEN", "-i", "document-save", "Received " + (e.paths || []).length + " file(s) from " + e.from, dir.replace(home, "~")])
            break
        case "error":
            lastError = e.text || ""
            if (e.id) { note(e.id, { state: "failed", text: e.text || "" }); offers = offers.filter(o => o.id !== e.id); confirms = confirms.filter(c => c.id !== e.id) }
            break
        default: return false
        }
        return true
    }
    Process {
        id: proc
        stdinEnabled: true
        stdout: SplitParser { onRead: line => root.handle(line) }
        stderr: SplitParser { onRead: line => { if (String(line).trim() !== "") root.lastError = String(line).replace(/^revish-raven: /, "") } }
        onRunningChanged: if (!running) { root.running = false; root.peers = []; root.offers = []; root.confirms = []; root.me = null }
        onExited: again.restart()
    }
    Timer { id: again; interval: 3000; onTriggered: if (root.wanted && !proc.running) root.start() }      // it fell: up again
}
