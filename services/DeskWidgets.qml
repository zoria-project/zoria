// DeskWidgets.qml — the widgets on the desktop and the desktop's edit mode (ROADMAP Open work 7.1).
//
// The widgets are a list in the settings (Config.desktopWidgets): (id, kind, screen, x, y, w, h, text), in pixels of
// their screen. Each is a window of its own on the bottom layer (modules/desktop/DeskWidgetWindow.qml), so only the
// widgets take input and the rest of the desktop stays the desktop's.
//
// Edit mode (modules/desktop/DesktopEditor.qml) opens with a left click on the empty desktop (Config.desktopLeftClick)
// or from the desktop menu: the widgets are drawn on an overlay where they move, resize and snap, a shelf adds new
// ones and an inspector sets the selected widget, the bar or the dock. A drag changes a working copy; it is written
// to the settings when the pointer lets go, so the file is not rewritten for every pixel. Undo walks back through
// what was written during this edit; Esc or Done keeps the layout.
// (No curly brace above the pragma: Quickshell stops looking for it at the first one.)
pragma Singleton
import QtQuick
import Quickshell
import qs.config

Singleton {
    id: root

    // what can be put on the desktop, with its size when it is put there (the bar's blocks are in the inspector)
    readonly property var kinds: [
        { kind: "clock", label: "Clock", desc: "the hour and the date", w: 300, h: 150 },
        { kind: "system", label: "System info", desc: "machine, kernel, memory, uptime", w: 380, h: 250 },
        { kind: "media", label: "Tapedeck", desc: "what is playing, with buttons", w: 320, h: 150 },
        { kind: "graph", label: "CPU / memory graph", desc: "the last two minutes", w: 320, h: 160 },
        { kind: "note", label: "Note", desc: "a few lines of your own", w: 260, h: 160 }
    ]
    function kindOf(k) { return kinds.find(x => x.kind === k) || null }
    readonly property int minSize: 80

    property bool editing: false
    property string editScreen: ""          // the screen the edit started on (the toolbar and shelf are there)
    property string selected: ""            // a widget's id, "bar", "dock" or ""
    property bool snap: true
    readonly property int grid: 24

    // the stored list (a drag moves only the drawn box, DesktopEditor.qml, and writes here when the pointer lets go)
    readonly property var items: Array.isArray(Config.desktopWidgets) ? Config.desktopWidgets.filter(w => w && kindOf(w.kind)) : []
    function item(id) { return items.find(w => w.id === id) || null }
    function shownOn(screenName, w) {
        // a widget whose screen is gone shows on the first screen
        const names = Quickshell.screens.map(s => s.name)
        return w.screen === screenName || (names.indexOf(w.screen) < 0 && names[0] === screenName)
    }
    // the system numbers are read often enough for a graph while a widget shows them (services/SysMon.qml)
    readonly property bool wantsNumbers: items.some(w => w.kind === "graph" || w.kind === "system")

    property var history: []                // what the list was before each change written during this edit

    function write(list) {
        history = history.concat([JSON.stringify(Array.isArray(Config.desktopWidgets) ? Config.desktopWidgets : [])])
        Settings.setConfig("desktopWidgets", list)
    }
    // settings changed from the inspector (the bar, the dock, your panels, a layout) go into the same history, as one
    // step {settings: {key: value before}} however many keys it sets
    // (the bar's height and the dock's icons are kept unscaled: Config.baseBarHeight, Config.baseDockIconSize)
    readonly property var unscaled: ({ barHeight: "baseBarHeight", dockIconSize: "baseDockIconSize" })
    function setSettings(values) {
        const before = {}
        for (const key in values) {
            const was = Config[unscaled[key] || key]
            if (JSON.stringify(was) !== JSON.stringify(values[key])) before[key] = was === undefined ? null : JSON.parse(JSON.stringify(was))
        }
        if (!Object.keys(before).length) return
        history = history.concat([JSON.stringify({ settings: before })])
        for (const key in before) Settings.setConfig(key, values[key])
    }
    function setSetting(key, value) { const v = {}; v[key] = value; setSettings(v) }
    function undo() {
        if (!history.length) return false
        const last = JSON.parse(history[history.length - 1])
        history = history.slice(0, -1)
        if (last && !Array.isArray(last) && last.settings) { for (const key in last.settings) Settings.setConfig(key, last.settings[key]) }
        else Settings.setConfig("desktopWidgets", last)
        if (selected.startsWith("panel:") && !panel(selected.slice(6))) selected = ""
        else if (selected !== "" && selected !== "bar" && selected !== "dock" && !selected.startsWith("panel:") && !item(selected)) selected = ""
        return true
    }

    // ---------------------------------------------------------------- the panels (ROADMAP 7.2)
    // One list: the bar, the dock and your own panels (Config.userPanels), each an entry with an id, a kind (bar, dock,
    // panel) and an edge. The bar's and the dock's fields are the settings they always had (barPosition, barMargin,
    // barIslands, barHeight, barStyle, barOrder, barStatusOrder; dockStyle, dockVisibility, dockIconSize), read and
    // written here: a preset sets those, so every preset and an older settings.json look as they did, with nothing
    // rewritten. An entry stored by hand under the id "bar" or "dock" in userPanels is not a panel of its own.
    readonly property bool barShown: Config.barStyle !== "deskpanel" && !Debug.off("bar")
    readonly property bool dockShown: !Debug.off("dock") && (Config.desktopLayout === "panel+dock" || Config.desktopLayout === "separate")
        && Config.dockStyle !== "none" && Config.dockStyle !== "taskstrip" && Config.barStyle !== "deskpanel"
    readonly property var barEntry: ({
        id: "bar", kind: "bar",
        edge: ["top", "bottom", "left", "right"].indexOf(Config.barPosition) >= 0 ? Config.barPosition : "top",
        float: Config.barMargin > 0, pieces: !!Config.barIslands, height: Config.baseBarHeight, style: Config.barStyle,
        hide: "never", reserve: true, order: Config.barOrder, chips: Config.barStatusOrder, blocks: Config.barModules
    })
    readonly property var dockEntry: ({
        id: "dock", kind: "dock", edge: Config.dockStyle === "nextstep" ? "right" : "bottom",
        float: Config.dockStyle === "floating", style: Config.dockStyle, hide: Config.dockVisibility,
        reserve: Config.dockVisibility === "always", iconSize: Config.baseDockIconSize, blocks: ["apps"]
    })
    // your own, as stored (what is written back), and as entries of the list
    readonly property var stored: Array.isArray(Config.userPanels) ? Config.userPanels.filter(p => p && p.id && p.id !== "bar" && p.id !== "dock") : []
    readonly property var userPanels: stored.map(p => Object.assign({ kind: "panel" }, p))
    readonly property var panels: (barShown ? [barEntry] : []).concat(dockShown ? [dockEntry] : []).concat(userPanels)
    function panel(id) { return id === "bar" ? barEntry : id === "dock" ? dockEntry : userPanels.find(p => p.id === id) || null }
    // a change to the bar or the dock, as the settings it is
    function barSettings(change) {
        const v = {}
        if (change.edge !== undefined) v.barPosition = change.edge
        if (change.float !== undefined) v.barMargin = change.float ? (Config.barMargin > 0 ? Config.barMargin : 8) : 0
        if (change.pieces !== undefined) v.barIslands = !!change.pieces
        if (change.height !== undefined) v.barHeight = change.height
        if (change.style !== undefined) v.barStyle = change.style
        if (change.order !== undefined) v.barOrder = change.order
        if (change.chips !== undefined) v.barStatusOrder = change.chips
        if (change.blocks !== undefined) v.barModules = change.blocks
        return v
    }
    function dockSettings(change) {
        const v = {}
        if (change.style !== undefined) v.dockStyle = change.style
        else if (change.edge === "right") v.dockStyle = "nextstep"
        else if (change.edge === "bottom" && Config.dockStyle === "nextstep") v.dockStyle = change.float === false ? "shelf" : "floating"
        else if (change.float !== undefined && Config.dockStyle !== "nextstep") v.dockStyle = change.float ? "floating" : "shelf"
        if (change.hide !== undefined) v.dockVisibility = change.hide
        if (change.iconSize !== undefined) v.dockIconSize = change.iconSize
        return v
    }
    // what each panel can hold, in the order the inspector offers them
    readonly property var blockKinds: ["launcher", "workspaces", "apps", "clock", "cpu", "mem", "vol", "net", "bat", "media", "control", "session",
        "panel:notes", "panel:media", "panel:dl", "panel:timer", "panel:net", "panel:nox", "panel:cfg", "spacer", "separator"]
    readonly property var panelDefaults: ({
        top: ["launcher", "workspaces", "spacer", "clock", "spacer", "vol", "net", "bat", "control"],
        bottom: ["launcher", "apps", "spacer", "clock"],
        left: ["launcher", "apps", "separator", "panel:notes", "panel:media", "panel:dl", "separator", "clock"],
        right: ["clock", "separator", "cpu", "mem", "vol", "net", "bat", "separator", "session"]
    })
    // what the edit mode's Add Panel offers (as Plasma's): its default blocks for the edge, nothing, or a side rail
    function addPanel(edge, kind) {
        if (["top", "bottom", "left", "right"].indexOf(edge) < 0) edge = "left"
        let n = 1
        while (panels.some(p => p.id === "p" + n)) n++
        const p = { id: "p" + n, edge, float: kind !== "default", align: "center", hide: "never", reserve: kind === "default",
                    blocks: kind === "empty" ? [] : panelDefaults[edge].slice() }
        setSetting("userPanels", stored.concat([p]))
        selected = "panel:" + p.id
        return p.id
    }
    function setPanel(id, change) {
        if (id === "bar") setSettings(barSettings(change))
        else if (id === "dock") setSettings(dockSettings(change))
        else setSetting("userPanels", stored.map(p => p.id === id ? Object.assign({}, p, change) : p))
    }
    // the bar and the dock are not taken away from here (their style says whether they are there: barStyle, dockStyle)
    function removePanel(id) {
        if (id === "bar" || id === "dock") return
        setSetting("userPanels", stored.filter(p => p.id !== id))
        if (selected === "panel:" + id) selected = ""
    }
    function moveBlock(id, i, by) {
        const p = panel(id)
        if (!p || p.kind !== "panel") return
        const b = p.blocks.slice(), j = i + by
        if (i < 0 || i >= b.length || j < 0 || j >= b.length) return
        const t = b[i]; b[i] = b[j]; b[j] = t
        setPanel(id, { blocks: b })
    }
    function addBlock(id, kind) { const p = panel(id); if (p && p.kind === "panel") setPanel(id, { blocks: p.blocks.concat([kind]) }) }
    function removeBlock(id, i) { const p = panel(id); if (p && p.kind === "panel") setPanel(id, { blocks: p.blocks.filter((b, k) => k !== i) }) }
    // where each panel is drawn, per screen, as the panels report it (modules/bar/UserPanel.qml): "id@screen" -> rect
    property var panelAreas: ({})
    property int barKeeps: 0            // set by the bar (modules/bar/Bar.qml)
    function panelArea(id, screenName, r) {
        const next = Object.assign({}, panelAreas)
        next[id + "@" + screenName] = { x: r.x, y: r.y, w: r.width, h: r.height }
        panelAreas = next
    }

    // ---------------------------------------------------------------- the bar's groups
    function moveGroup(group, by) {
        const order = Config.barGroups.slice().sort((a, b) => orderIndex(a) - orderIndex(b))
        const i = order.indexOf(group), j = Math.max(0, Math.min(order.length - 1, i + by))
        if (i < 0 || j === i) return
        order.splice(i, 1)
        order.splice(j, 0, group)
        setSetting("barOrder", order)
    }
    function orderIndex(g) {
        const o = Array.isArray(Config.barOrder) ? Config.barOrder : []
        const i = o.indexOf(g)
        return i >= 0 ? i : Config.barGroups.indexOf(g) + 0.5
    }
    // ---------------------------------------------------------------- the chips of the bar's status island (ROADMAP 7.2)
    function moveChip(chip, by) {
        const order = Config.barStatusChips.slice().sort((a, b) => chipIndex(a) - chipIndex(b))
        const i = order.indexOf(chip), j = Math.max(0, Math.min(order.length - 1, i + by))
        if (i < 0 || j === i) return
        order.splice(i, 1)
        order.splice(j, 0, chip)
        setSetting("barStatusOrder", order)
    }
    function chipIndex(c) {
        const o = Array.isArray(Config.barStatusOrder) ? Config.barStatusOrder : []
        const i = o.indexOf(c)
        return i >= 0 ? i : Config.barStatusChips.indexOf(c) + 0.5
    }

    // ---------------------------------------------------------------- layouts to start from
    readonly property var layouts: [
        { key: "islands", label: "Islands", desc: "the bar in pieces at the top, a floating dock",
          set: { barPosition: "top", barIslands: true, desktopLayout: "panel+dock", dockStyle: "floating" } },
        { key: "taskbar", label: "Taskbar", desc: "one bar at the bottom with the windows on it",
          set: { barPosition: "bottom", barIslands: false, barStyle: "taskbar", desktopLayout: "panel" } },
        { key: "topdock", label: "Top bar + dock", desc: "the classic two",
          set: { barPosition: "top", barIslands: false, desktopLayout: "panel+dock", dockStyle: "floating" } },
        { key: "sidebar", label: "Side bar", desc: "the bar down the left edge, a floating dock",
          set: { barPosition: "left", barIslands: false, desktopLayout: "panel+dock", dockStyle: "floating" } },
        { key: "rail", label: "Side rail", desc: "a floating column on the left, the bar stays",
          rail: true, set: {} }
    ]
    function applyLayout(key) {
        const l = layouts.find(x => x.key === key)
        if (!l) return false
        const values = Object.assign({}, l.set)
        if (l.rail && !userPanels.some(p => p.edge === "left")) {
            let n = 1
            while (stored.some(p => p.id === "p" + n)) n++
            values.userPanels = stored.concat([{ id: "p" + n, edge: "left", float: true, align: "center", hide: "never", reserve: false, blocks: panelDefaults.left.slice() }])
        }
        setSettings(values)
        return true
    }

    function enter(screenName) {
        editScreen = screenName || (Quickshell.screens.length ? Quickshell.screens[0].name : "")
        history = []
        selected = ""
        editing = true
    }
    function leave() {
        editing = false
        selected = ""
        history = []
    }
    function toggle(screenName) { if (editing) leave(); else enter(screenName) }

    function nextId() {
        let n = 1
        while (items.some(w => w.id === "w" + n)) n++
        return "w" + n
    }
    function add(kind, screenName, x, y) {
        const k = kindOf(kind)
        if (!k) return ""
        const scr = Quickshell.screens.find(s => s.name === (screenName || editScreen)) || Quickshell.screens[0]
        // wholly on its screen
        const sx = scr ? Math.max(0, Math.min(scr.width - k.w, x)) : x, sy = scr ? Math.max(0, Math.min(scr.height - k.h, y)) : y
        const w = { id: nextId(), kind, screen: scr ? scr.name : (screenName || editScreen), x: Math.round(sx), y: Math.round(sy), w: k.w, h: k.h }
        if (kind === "note") w.text = "A note of your own"
        write(items.concat([w]))
        selected = w.id
        return w.id
    }
    function remove(id) {
        write(items.filter(w => w.id !== id))
        if (selected === id) selected = ""
    }
    // a widget moved, resized or given new text
    function commit(id, change) { write(items.map(w => w.id === id ? Object.assign({}, w, change) : w)) }

    // Snapping: to the grid, and to the edges and centres of the other widgets on the same screen, within 10 px.
    function snapRect(id, r, screenName, sw, sh) {
        if (!snap) return r
        const near = 10
        const others = items.filter(w => w.id !== id && shownOn(screenName, w))
        const xs = [0, sw / 2, sw], ys = [0, sh / 2, sh]
        for (const o of others) { xs.push(o.x, o.x + o.w, o.x + o.w / 2); ys.push(o.y, o.y + o.h, o.y + o.h / 2) }
        function best(v, lines) {
            let out = null
            for (const l of lines) if (Math.abs(v - l) <= near && (out === null || Math.abs(v - l) < Math.abs(v - out))) out = l
            return out
        }
        function fit(pos, size, lines) {
            const a = best(pos, lines), b = best(pos + size, lines), c = best(pos + size / 2, lines)
            if (a !== null) return a
            if (b !== null) return b - size
            if (c !== null) return c - size / 2
            return Math.round(pos / grid) * grid
        }
        return { x: Math.round(fit(r.x, r.w, xs)), y: Math.round(fit(r.y, r.h, ys)), w: r.w, h: r.h }
    }
    // the lines a rectangle sits on, for drawing the guides
    function guides(id, r, screenName, sw, sh) {
        const out = { x: [], y: [] }
        const xs = [sw / 2], ys = [sh / 2]
        for (const o of items.filter(w => w.id !== id && shownOn(screenName, w))) { xs.push(o.x, o.x + o.w); ys.push(o.y, o.y + o.h) }
        for (const l of xs) if (l === r.x || l === r.x + r.w || l === r.x + r.w / 2) out.x.push(l)
        for (const l of ys) if (l === r.y || l === r.y + r.h || l === r.y + r.h / 2) out.y.push(l)
        return out
    }
}
