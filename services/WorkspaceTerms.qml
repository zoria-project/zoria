// Stable pane IDs keep the PTYs alive as the split tree changes shape.
pragma Singleton
import QtQuick
import Quickshell

Singleton {
    property var entries: ({})
    property var layouts: ({})
    property int nextId: -1
    readonly property var workspaces: Object.keys(entries).map(Number)
    function panes(ws) { return workspaces.filter(id => entries[id].ws === ws) }
    function has(ws) { return panes(ws).length > 0 }
    function start(n, x, y, screen) {
        if (has(n) || !Number.isInteger(n) || n < 1) return
        const next = Object.assign({}, entries)
        next[n] = { ws: n, x, y, output: screen ? screen.name : "", passive: false, transparent: false, w: 650, h: 380 }
        entries = next
    }
    function update(id, changes) {
        if (!entries[id]) return
        const next = Object.assign({}, entries)
        next[id] = Object.assign({}, entries[id], changes)
        entries = next
    }
    function layout(ws, tree) {
        const next = Object.assign({}, layouts)
        if (tree) next[ws] = tree
        else delete next[ws]
        layouts = next
    }
    function replace(node, id, value) {
        if (node.id !== undefined) return node.id === id ? value : node
        const a = replace(node.a, id, value), b = replace(node.b, id, value)
        if (!a || !b) return a || b
        return Object.assign({}, node, { a, b })
    }
    function split(id, axis) {
        const item = entries[id]
        if (!item || !layouts[item.ws]) return
        const other = nextId--
        const next = Object.assign({}, entries)
        next[other] = Object.assign({}, item, { passive: false })
        layout(item.ws, replace(layouts[item.ws], id, { axis, ratio: 0.5, a: {id}, b: {id:other} }))
        entries = next
    }
    function close(id) {
        const item = entries[id]
        if (!item) return
        const next = Object.assign({}, entries)
        delete next[id]
        entries = next
        if (layouts[item.ws]) layout(item.ws, replace(layouts[item.ws], id, null))
    }
    function minimum(node, axis) {
        if (node.id !== undefined) return axis === "x" ? 160 : 90
        const a = minimum(node.a, axis), b = minimum(node.b, axis)
        return node.axis === axis ? a + b : Math.max(a, b)
    }
    // Each edge remembers the divider that created it, even after nested splits.
    function tile(node, id, rect) {
        if (!node) return null
        if (node.id !== undefined) return node.id === id ? rect : null
        const a = Object.assign({}, rect), b = Object.assign({}, rect)
        const x = node.axis === "x"
        const size = x ? "w" : "h", pos = node.axis
        const lo = minimum(node.a, pos), hi = rect[size] - minimum(node.b, pos)
        const cut = lo <= hi ? Math.max(lo, Math.min(hi, Math.round(rect[size] * node.ratio)))
                             : Math.round(rect[size] * node.ratio)
        const edge = { node, size: rect[size], cut }
        a[size] = cut
        b[pos] += cut
        b[size] -= cut
        a[x ? "right" : "bottom"] = b[x ? "left" : "top"] = edge
        return tile(node.a, id, a) || tile(node.b, id, b)
    }
    function resize(ws, edge, delta) {
        if (!edge || !layouts[ws] || edge.size < 1) return
        const lo = minimum(edge.node.a, edge.node.axis)
        const hi = edge.size - minimum(edge.node.b, edge.node.axis)
        if (lo > hi) return
        edge.node.ratio = Math.max(lo, Math.min(hi, edge.cut + delta)) / edge.size
        layout(ws, layouts[ws])
    }
    function menu(ws, x, y, screen) {
        const ids = panes(ws)
        if (!ids.length) start(ws, x, y, screen)
        else if (ids.length === 1) paneMenu(ids[0], x, y, screen)
        else Menus.open(ids.map((id, i) => ({
            label: "Terminal " + (i + 1) + (entries[id].passive ? "  ·  Click Through" : ""),
            run: () => paneMenu(id, x, y, screen)
        })), x, y, screen)
    }
    function paneMenu(id, x, y, screen, rect) {
        const item = entries[id]
        if (!item) return
        const tree = layouts[item.ws]
        if (tree && !rect) {
            const output = Quickshell.screens.find(s => s.name === item.output) || screen || Quickshell.screens[0]
            rect = tile(tree, id, { x: 0, y: 0, w: output.width, h: output.height })
        }
        const choices = []
        if (!tree) choices.push({ label: "Move Here", run: () => update(id, { x, y, output: screen ? screen.name : "" }) })
        choices.push(
            { label: item.transparent ? "Opaque Background" : "Transparent Background", run: () => update(id, { transparent: !item.transparent }) },
            { label: item.passive ? "Enable Input" : "Click Through", run: () => update(id, { passive: !item.passive }) },
            null)
        if (!tree) choices.push({ label: "Fill Wallpaper", run: () => layout(item.ws, {id}) })
        else {
            if (!rect || rect.w >= 320) choices.push({ label: "Split Right", run: () => split(id, "x") })
            if (!rect || rect.h >= 180) choices.push({ label: "Split Below", run: () => split(id, "y") })
            if (tree.id === id) choices.push({ label: "Restore Floating Size", run: () => layout(item.ws, null) })
        }
        choices.push(null, { label: "Close Desktop Terminal…", run: () => Menus.open([
            { label: "Cancel", run: () => {} },
            { label: "End Terminal Session", run: () => close(id) }
        ], x, y, screen) })
        Menus.open(choices, x, y, screen)
    }
}
