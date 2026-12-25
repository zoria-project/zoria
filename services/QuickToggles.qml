// QuickToggles.qml — persistent, granular layout for CONTROL quick buttons.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root
    // each is named after the thing and lit while that thing is on, by the same words everywhere (CONTROL, the menu, Settings)
    readonly property var defaults: [
        { id: "wifi", title: "Wi-Fi" }, { id: "bluetooth", title: "Bluetooth" },
        { id: "night", title: "Night light" }, { id: "dnd", title: "Do not disturb" },
        { id: "mute", title: "Sound" }, { id: "mic", title: "Microphone" },
        { id: "awake", title: "Stay awake" }, { id: "remind", title: "Reminders" },
        { id: "mail", title: "Mail" }
    ]
    // what a tile says when its whole title does not fit (a narrow panel): a word, not "Do not di…"
    readonly property var shortTitles: ({ "dnd": "Quiet", "mic": "Mic", "night": "Night", "remind": "Remind" })
    readonly property var formerTitles: ({ "mute": "Speaker mute", "mic": "Microphone mute", "awake": "No sleep", "remind": "Reminder" })      // until 0.1.0beta0-28: a saved one is no name of yours
    property int columns: 3
    property var items: defaults.map((x, i) => ({
        id: x.id, title: x.title, builtin: true, command: "", shown: true,
        row: Math.floor(i / 3), column: i % 3, span: 1
    }))
    property int nextId: 1
    property bool loaded: false
    readonly property var ids: items.map(x => x.id)
    readonly property var visibleIds: items.filter(x => x.shown !== false).map(x => x.id)

    function get(id) { return items.find(x => x.id === id) || null }
    function safe(command) {
        const c = String(command || "").trim()
        return c !== "" && !/[\r\n]/.test(c)
            && !/(^|[;&|]\s*)(sudo|doas|pkexec|su)(\s|$)/i.test(c)
    }
    function mutate(id, changes) {
        items = items.map(x => x.id === id ? Object.assign({}, x, changes) : x)
        save()
    }
    function setTitle(id, title) {
        const value = String(title || "").trim()
        if (value !== "") mutate(id, { title: value })
    }
    function toggle(id) { const x = get(id); if (x) mutate(id, { shown: x.shown === false }) }
    function setColumns(value) {
        columns = Math.max(1, Math.min(6, Math.round(value)))
        items = items.map(x => Object.assign({}, x, {
            column: Math.min(columns - 1, x.column), span: Math.min(columns, x.span)
        }))
        save()
    }
    function shift(id, axis, delta) {
        const x = get(id)
        if (!x) return
        if (axis === "row") mutate(id, { row: Math.max(0, x.row + delta) })
        else if (axis === "column") mutate(id, { column: Math.max(0, Math.min(columns - 1, x.column + delta)) })
        else if (axis === "span") mutate(id, { span: Math.max(1, Math.min(columns - x.column, x.span + delta)) })
    }
    function add(title, command) {
        const t = String(title || "").trim(), c = String(command || "").trim()
        if (t === "" || !safe(c)) return false
        const id = "custom-" + nextId++
        const slot = items.length
        items = items.concat([{ id: id, title: t, builtin: false, command: c, shown: true,
            row: Math.floor(slot / columns), column: slot % columns, span: 1 }])
        save()
        return true
    }
    function remove(id) {
        const x = get(id)
        if (x && !x.builtin) { items = items.filter(y => y.id !== id); save() }
    }
    function reset() {
        columns = 3
        items = defaults.map((x, i) => ({ id: x.id, title: x.title, builtin: true,
            command: "", shown: true, row: Math.floor(i / 3), column: i % 3, span: 1 }))
        save()
    }
    function save() {
        if (loaded) file.setText(JSON.stringify({ columns: columns, items: items, nextId: nextId }, null, 2) + "\n")
    }

    FileView {
        id: file
        path: Quickshell.statePath("quick-toggles.json")
        printErrors: false
        onLoaded: {
            try {
                const o = JSON.parse(file.text()) || ({})
                root.columns = Math.max(1, Math.min(6, Number(o.columns) || 3))
                const saved = Array.isArray(o.items) ? o.items : []
                const merged = []
                for (let i = 0; i < root.defaults.length; i++) {
                    const d = root.defaults[i], s = saved.find(x => x && x.id === d.id) || ({})
                    merged.push({ id: d.id, title: s.title && s.title !== root.formerTitles[d.id] ? s.title : d.title, builtin: true, command: "",
                        shown: s.shown !== false, row: Math.max(0, Number(s.row) || 0),
                        column: Math.max(0, Math.min(root.columns - 1, Number(s.column) || 0)),
                        span: Math.max(1, Math.min(root.columns, Number(s.span) || 1)) })
                }
                for (const s of saved) if (s && s.builtin === false && root.safe(s.command)) merged.push(s)
                root.items = merged
                root.nextId = Number(o.nextId) || 1
            } catch (e) {}
            root.loaded = true
        }
        onLoadFailed: root.loaded = true
    }
}
