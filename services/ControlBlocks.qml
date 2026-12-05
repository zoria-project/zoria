// ControlBlocks.qml — user-defined cards for CONTROL, persisted per shell.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root
    property var items: []
    property int nextId: 1
    property bool loaded: false

    function safeCommand(command) {
        const c = String(command || "").trim()
        if (c === "") return true
        if (/[\r\n]/.test(c)) return false
        return !/(^|[;&|]\s*)(sudo|doas|pkexec|su)(\s|$)/i.test(c)
    }
    function add(title, body, command) {
        const t = String(title || "").trim()
        const b = String(body || "").trim()
        const c = String(command || "").trim()
        if (t === "" || !safeCommand(c)) return false
        items = items.concat([{ id: nextId++, title: t, body: b, command: c }])
        save()
        return true
    }
    function remove(item) { items = items.filter(x => x.id !== item.id); save() }
    function move(item, delta) {
        const from = items.findIndex(x => x.id === item.id)
        const to = Math.max(0, Math.min(items.length - 1, from + delta))
        if (from < 0 || from === to) return
        const copy = items.slice()
        const picked = copy.splice(from, 1)[0]
        copy.splice(to, 0, picked)
        items = copy
        save()
    }
    function run(item) {
        if (item && item.command && safeCommand(item.command)) Quickshell.execDetached(["sh", "-lc", item.command])
    }
    function save() {
        if (loaded) file.setText(JSON.stringify({ items: items, nextId: nextId }, null, 2) + "\n")
    }
    FileView {
        id: file
        path: Quickshell.statePath("control-blocks.json")
        printErrors: false
        onLoaded: {
            try {
                const o = JSON.parse(file.text())
                root.items = (o.items || []).filter(x => x && x.title)
                root.nextId = o.nextId || root.items.length + 1
            } catch (e) {}
            root.loaded = true
        }
        onLoadFailed: root.loaded = true
    }
}
