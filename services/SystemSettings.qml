pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root
    property var schema: []
    property var values: ({})
    property var unavailable: []
    property var pending: []
    property string status: ""
    readonly property bool busy: process.running
    function refresh() {
        if (process.running) return
        process.command = [Quickshell.shellPath("bin/revish-helper"), "system", "read"]
        process.running = true
    }
    function set(key, value) {
        pending = pending.filter(p => p.key !== key).concat([{ key: key, value: value }])
        status = "Applying…"
        debounce.restart()
    }
    function next() {
        if (process.running || !pending.length) return
        const job = pending[0]
        pending = pending.slice(1)
        process.command = [Quickshell.shellPath("bin/revish-helper"), "system", "set", job.key, JSON.stringify(job.value)]
        process.running = true
    }
    Timer { id: debounce; interval: 200; onTriggered: root.next() }
    Process {
        id: process
        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    const data = JSON.parse(text)
                    root.schema = data.fields
                    const values = {}
                    for (const field of data.fields) values[field.key] = field.value
                    root.values = values
                    root.unavailable = data.errors || []
                    root.status = ""
                } catch (e) { root.status = "Could not read system settings: " + e }
            }
        }
        stderr: StdioCollector { onStreamFinished: if (text.trim()) root.status = text.trim() }
        onExited: Qt.callLater(root.next)
    }
    Component.onCompleted: refresh()
}
