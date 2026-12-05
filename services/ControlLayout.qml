// ControlLayout.qml — order and visibility of the built-in CONTROL sections.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root
    readonly property var defaults: [
        { key: "quick", label: "QUICK TOGGLES" },
        { key: "reminders", label: "REMINDERS" },
        { key: "custom", label: "CUSTOM BLOCKS" },
        { key: "power", label: "POWER PROFILE" },
        { key: "sliders", label: "AUDIO + BRIGHTNESS" },
        { key: "media", label: "MEDIA" },
        { key: "agenda", label: "UP NEXT" },
        { key: "soundtrack", label: "SOUNDTRACK" },
        { key: "resources", label: "RESOURCES" },
        { key: "notifications", label: "NOTIFICATIONS" },
        { key: "session", label: "SESSION ACTIONS" }
    ]
    property var items: defaults.map(x => ({ key: x.key, label: x.label, shown: true }))
    property bool loaded: false

    function row(key) {
        const i = items.findIndex(x => x.key === key)
        return i < 0 ? defaults.length : i
    }
    function shown(key) {
        const item = items.find(x => x.key === key)
        return !item || item.shown !== false
    }
    function toggle(item) {
        items = items.map(x => x.key === item.key ? Object.assign({}, x, { shown: x.shown === false }) : x)
        save()
    }
    function setLabel(item, label) {
        const value = String(label || "").trim()
        if (value === "") return
        items = items.map(x => x.key === item.key ? Object.assign({}, x, { label: value }) : x)
        save()
    }
    function setRow(item, row) {
        const from = items.findIndex(x => x.key === item.key)
        const to = Math.max(0, Math.min(items.length - 1, Math.round(row)))
        if (from < 0 || from === to) return
        const copy = items.slice(), picked = copy.splice(from, 1)[0]
        copy.splice(to, 0, picked)
        items = copy
        save()
    }
    function move(item, delta) {
        const from = items.findIndex(x => x.key === item.key)
        const to = Math.max(0, Math.min(items.length - 1, from + delta))
        if (from < 0 || from === to) return
        const copy = items.slice()
        const picked = copy.splice(from, 1)[0]
        copy.splice(to, 0, picked)
        items = copy
        save()
    }
    function reset() {
        items = defaults.map(x => ({ key: x.key, label: x.label, shown: true }))
        save()
    }
    function save() {
        if (loaded) file.setText(JSON.stringify({ items: items }, null, 2) + "\n")
    }

    FileView {
        id: file
        path: Quickshell.statePath("control-layout.json")
        printErrors: false
        onLoaded: {
            try {
                const saved = (JSON.parse(file.text()) || {}).items || []
                const merged = saved.filter(x => x && root.defaults.some(d => d.key === x.key))
                // a section that is new since the layout was saved goes to its own place, not to the bottom
                root.defaults.forEach((d, i) => { if (!merged.some(x => x.key === d.key)) merged.splice(Math.min(i, merged.length), 0, { key: d.key, label: d.label, shown: true }) })
                root.items = merged.map(x => {
                    const d = root.defaults.find(y => y.key === x.key)
                    return { key: x.key, label: x.label || d.label, shown: x.shown !== false }
                })
            } catch (e) {}
            root.loaded = true
        }
        onLoadFailed: root.loaded = true
    }
}
