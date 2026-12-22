// FKeys.qml — the apps behind the function keys (PRESETS 5.8): pinned apps first, then every other running one, ten at most.
// F1 is the first, F10 the tenth. Activating an app that is running focuses it (the next window if it is already focused);
// one that is not running starts it. The DOS key bar draws this list; the compositor binds Super+F1..F10 to `action fkey N`.
pragma Singleton
import QtQuick
import Quickshell
import qs.config
import qs.services

Singleton {
    id: root

    function matchKeys(id, entry) {
        const keys = [id.toLowerCase(), id.split(".").pop().toLowerCase()]
        if (entry && entry.command && entry.command.length > 0)
            keys.push(String(entry.command[0]).split("/").pop().toLowerCase())
        return keys
    }
    function shortName(name) {
        const first = String(name || "?").trim().split(/\s+/)[0]
        return first.length > 7 ? first.slice(0, 7) : first
    }

    // [{ key, name, entry, windows: [{id, cls}], running }]
    readonly property var entries: {
        DesktopEntries.applications.values            // dependency: recompute once the .desktop files are indexed
        const wins = Windows.windows
        const used = {}
        const out = []
        for (const id of Pins.current) {
            const entry = DesktopEntries.byId(id)
            if (!entry) continue
            const keys = matchKeys(id, entry)
            const ws = wins.filter(w => keys.indexOf(w.cls) >= 0)
            for (const w of ws) used[w.id] = true
            out.push({ key: id, name: shortName(entry.name), entry: entry, windows: ws, running: ws.length > 0 })
        }
        const extra = {}
        for (const w of wins) {
            if (used[w.id]) continue
            if (!extra[w.cls]) {
                const entry = DesktopEntries.byId(w.cls) || DesktopEntries.heuristicLookup(w.cls)
                extra[w.cls] = { key: w.cls, name: shortName(entry ? entry.name : w.cls), entry: entry, windows: [], running: true }
                out.push(extra[w.cls])
            }
            extra[w.cls].windows.push(w)
        }
        return out.slice(0, 10)
    }

    function activeIn(e) { return !!e && e.windows.some(w => w.id === Windows.activeId) }
    function press(n) {
        const e = entries[n - 1]
        if (!e) return
        if (e.windows.length === 0) { if (e.entry) AppStart.run(e.entry); return }
        const at = e.windows.findIndex(w => w.id === Windows.activeId)
        Windows.activate(e.windows[(at + 1) % e.windows.length].id)      // an app with several windows cycles
    }
}
