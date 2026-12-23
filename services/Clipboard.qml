// Clipboard.qml — clipboard history (scripts/clipboard.sh: cliphist, CopyQ or Klipper).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    property string backend: ""
    property var items: []          // [{ id, text }]
    property bool loading: false
    property string liveText: ""
    function snapshot(hex) {
        if (!hex || hex.length > 2097152) return ""
        try {
            const value = decodeURIComponent(hex.replace(/../g, "%$&"))
            return value.includes("\0") ? "" : value
        } catch (e) { return "" } // binary or invalid UTF-8
    }

    // Queue only the latest replacement while wl-copy takes ownership.
    // stdin keeps large values out of the system argument list.
    property var pending: null
    function setText(value) {
        if (!Quickshell.env("WAYLAND_DISPLAY")) { Quickshell.clipboardText = value; return }
        pending = value
        sendPending()
    }
    function sendPending() {
        if (writer.running || pending === null) return
        writer.stdinEnabled = true
        writer.running = true
    }
    Process {
        id: writer
        command: ["wl-copy", "--type", "text/plain;charset=utf-8"]
        onStarted: {
            write(root.pending)
            root.pending = null
            stdinEnabled = false
        }
        onExited: code => {
            if (code !== 0) console.warn("Clipboard write failed", code)
            if (root.pending !== null) Qt.callLater(root.sendPending)
        }
    }

    // One decoder at a time. Discard stale rows on search, scroll or close.
    property var previewQueue: []
    property var previewTarget: null
    function preview(row) {
        previewQueue.push({row: row, id: row.requested})
        Qt.callLater(nextPreview)
    }
    function nextPreview() {
        if (previewTarget || decoder.running) return
        while (previewQueue.length) {
            const job = previewQueue.shift()
            if (!job.row || job.row.requested !== job.id) continue
            previewTarget = job
            decoder.command = script(["thumbnail", job.id])
            decoder.running = true
            return
        }
    }
    Process {
        id: decoder
        stdout: SplitParser {
            onRead: data => {
                const job = root.previewTarget
                if (job && job.row && job.row.requested === job.id && data.startsWith("iVBOR"))
                    job.row.png = data
            }
        }
        onExited: {
            root.previewTarget = null
            Qt.callLater(root.nextPreview)
        }
    }
    function historyItem(id, label) {
        const match = backend === "cliphist" && /^\d+$/.test(id)
            && /^\[\[ binary data (?:([\d.]+ [KMGT]?i?B) )?(png|jpeg|jpg|webp|gif|bmp|tiff)(?: (\d+x\d+))? \]\]$/i.exec(label)
        if (!match) return {id: id, text: label}
        return {id: id, image: true, text: [match[2].toUpperCase(), match[3], match[1]].filter(Boolean).join("  ·  ")}
    }

    function script(args) { return ["sh", Quickshell.shellPath("scripts/clipboard.sh")].concat(args) }
    function refresh() { if (!listProc.running) { loading = true; listProc.running = true } }
    function copy(id) { Quickshell.execDetached(script(["copy", String(id)])) }
    // the whole text of an entry (a row shows its beginning): done(text), one at a time
    property var whole: null
    function textOf(id, done) { whole = null; reader.running = false; whole = done; reader.command = script(["text", String(id)]); reader.running = true }
    Process {
        id: reader
        stdout: StdioCollector { onStreamFinished: { const f = root.whole; root.whole = null; if (f) f(text) } }
    }
    function remove(id) { items = items.filter(i => i.id !== id); Quickshell.execDetached(script(["delete", String(id)])) }
    function clear() { items = []; Quickshell.execDetached(script(["clear"])) }

    Process {
        id: backendProc
        running: true
        command: root.script(["backend"])
        stdout: StdioCollector { onStreamFinished: root.backend = text.trim() }
    }

    // A snapshot is one bounded hex line, never a partial history preview.
    readonly property bool watchLive: backend !== "" && !!Quickshell.env("WAYLAND_DISPLAY")
    // Started only once the backend is known, and its command set from it: bound as `running: watchLive`, the
    // process could start before its command saw the new backend and run the keeper in "live" mode, so cliphist
    // never stored a copy (found by tests/locket_panel.py, 2026-12-16).
    onBackendChanged: Qt.callLater(() => { if (root.watchLive && !watcher.running) watcher.running = true })
    Process {
        id: watcher
        running: false
        command: ["wl-paste", "--no-newline", "--watch", "sh", Quickshell.shellPath("scripts/clip-keeper.sh"), root.backend === "cliphist" ? "snapshot" : "live"]
        stdout: SplitParser {
            onRead: data => {
                root.liveText = root.snapshot(data.slice(1))
                if (root.backend !== "none") refreshSoon.restart()
            }
        }
        onExited: restartWatcher.start()
    }
    Timer { id: refreshSoon; interval: 180; onTriggered: root.refresh() }
    Timer { id: restartWatcher; interval: 3000; onTriggered: if (root.watchLive) watcher.running = true }

    // keeps clipboard contents alive after the source app closes (no Klipper without Plasma panels)
    Process {
        id: persist
        running: Config.clipboardPersist
        command: ["sh", "-c", "command -v wl-clip-persist >/dev/null && exec wl-clip-persist --clipboard regular"]
    }

    Process {
        id: listProc
        command: root.script(["list"])
        stdout: StdioCollector {
            onStreamFinished: {
                const out = []
                for (const line of text.split("\n")) {
                    const i = line.indexOf("\t")
                    if (i < 0) continue
                    out.push(root.historyItem(line.slice(0, i), line.slice(i + 1)))
                }
                root.items = out
                root.loading = false
            }
        }
    }
}
