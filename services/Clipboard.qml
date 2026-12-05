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

    function script(args) { return ["sh", Quickshell.shellPath("scripts/clipboard.sh")].concat(args) }
    function refresh() { if (!listProc.running) { loading = true; listProc.running = true } }
    function copy(id) { Quickshell.execDetached(script(["copy", String(id)])) }
    function remove(id) { items = items.filter(i => i.id !== id); Quickshell.execDetached(script(["delete", String(id)])) }
    function clear() { items = []; Quickshell.execDetached(script(["clear"])) }

    Process {
        id: backendProc
        running: true
        command: root.script(["backend"])
        stdout: StdioCollector { onStreamFinished: root.backend = text.trim() }
    }

    // stores every copy in cliphist and restores the newest entry when the clipboard empties
    Process {
        id: watcher
        running: root.backend === "cliphist"
        command: ["wl-paste", "--watch", "sh", Quickshell.shellPath("scripts/clip-keeper.sh")]
        onExited: restartWatcher.start()
    }
    Timer { id: restartWatcher; interval: 3000; onTriggered: if (root.backend === "cliphist") watcher.running = true }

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
                    out.push({ id: line.slice(0, i), text: line.slice(i + 1) })
                }
                root.items = out
                root.loading = false
            }
        }
    }
}
