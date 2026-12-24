// EditGrab.qml — Edit Desktop: the bar, the dock and the panels of your own, taken hold of where they stand.
//
//   a block             dragged along its panel, onto another one, into the middle of the bar; let go off a panel it is taken off
//   the panel itself    (where no block is) dragged to another edge of the screen; the free edges show themselves
//   the grips           at the ends its length, on the inner edge its thickness (the dock: the size of its icons)
//
// What a drag would do is done at once, on the real bar (DeskWidgets.tryOut), and written when it is let go, as one step of
// Undo; Esc puts it back. The panels themselves say where their blocks are (DeskWidgets.holders: place(), blockRects(),
// picture()), so nothing here knows how any of them is drawn.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components
import "../bar/barLayout.js" as BarLayout

Item {
    id: root
    property string screenName: ""
    property color ink: Theme.accent
    property bool dragging: false                // something is carried, moved or pulled now
    signal chosen(string id, var block)          // a click on a panel, on this block of it (or null)

    // what stands on this screen now: [{ id, holder, area, blocks }]
    property var spots: []
    property string seen: ""
    function look() {
        const out = []
        for (const key in DeskWidgets.holders) {
            const at = key.indexOf("@"), h = DeskWidgets.holders[key]
            if (key.slice(at + 1) !== screenName || !h || !h.visible) continue
            const a = h.place()
            if (a.w > 0 && a.h > 0) out.push({ id: key.slice(0, at), holder: h, area: a, blocks: h.blockRects() })
        }
        const text = JSON.stringify(out.map(s => [s.id, s.area, s.blocks]))
        if (text === seen) return
        seen = text
        spots = out
    }
    Timer { interval: root.dragging ? 30 : 150; running: root.visible; repeat: true; triggeredOnStart: true; onTriggered: root.look() }
    function spot(id) { return spots.find(s => s.id === id) || null }
    function edgeOf(id) { const p = DeskWidgets.panel(id); return p ? p.edge : "top" }
    function upright(id) { const e = edgeOf(id); return e === "left" || e === "right" }
    function holds(r, x, y, by) { return x >= r.x - by && x <= r.x + r.w + by && y >= r.y - by && y <= r.y + r.h + by }

    // what is under a point: a grip, a block or a panel
    function under(x, y) {
        for (const s of spots.slice().reverse()) {
            const a = s.area, up = upright(s.id), e = edgeOf(s.id)
            if (!holds(a, x, y, 7)) continue
            const p = up ? y : x, from = up ? a.y : a.x, to = from + (up ? a.h : a.w), mid = (from + to) / 2
            if (s.id !== "dock" && p <= from + 4) return { what: "from", id: s.id }
            if (s.id !== "dock" && p >= to - 4) return { what: "to", id: s.id }
            const inner = e === "top" ? a.y + a.h - y : e === "bottom" ? y - a.y : e === "left" ? a.x + a.w - x : x - a.x
            if (inner <= 4 && Math.abs(p - mid) <= 44) return { what: "thick", id: s.id }
            const b = s.blocks.find(b => b.name !== "tasks" && holds(b, x, y, 0))
            return b ? { what: "block", id: s.id, block: b } : { what: "panel", id: s.id }
        }
        return null
    }

    // ---------------------------------------------------------------- the drag
    property var held: null                      // what under() said where it was taken hold of
    property point start
    property point here
    property var picture: null                   // the grabbed picture, kept as long as it is shown
    property string target: ""                   // the panel or the edge it would go to, "" for none
    property bool refused: false                 // that panel cannot hold it
    property string word: ""                     // said beside the pointer
    property string shownAt: ""

    function take(hit) {
        held = Object.assign({ area: spot(hit.id).area }, hit)
        dragging = true
        shownAt = ""
        const h = spot(hit.id).holder
        if (hit.what !== "block" && hit.what !== "panel") return
        const turn = hold()
        if (!h.picture(hit.what === "block" ? hit.block.name : "", r => { if (turn === turns) { root.picture = r; go() } }, hit.what === "block" ? hit.block.index : 0)) go()
    }
    // Nothing on the panels changes before the picture of what is carried is there: an item that is destroyed while Qt draws
    // its picture (a panel builds its blocks anew at every change) takes the whole shell down (Qt 6.12, QQuickItemGrabResult).
    // It is a frame's wait; what is let go meanwhile is let go when the picture has come.
    property bool waiting: false
    property int turns: 0
    property var after: null
    function hold() { waiting = true; after = null; patience.restart(); return ++turns }
    function go() {
        if (!waiting) return
        waiting = false
        patience.stop()
        const a = after
        after = null
        if (!dragging) return
        move(here.x, here.y)
        if (a) drop(a.keep)
    }
    Timer { id: patience; interval: 2000; onTriggered: root.go() }
    // ---- a tile of the shelf (modules/desktop/EditShelf.qml)
    property var landing: null                   // where it would lie on the desktop
    function lift(tile, picture, x, y) {
        if (picture) { if (dragging && held && held.tile === tile) { root.picture = picture; go() } return }
        held = { what: tile.fresh || tile.back ? "newpanel" : "tile", tile: tile, id: "", area: { x: 0, y: 0, w: 170, h: 118 }, block: { name: "", x: 0, y: 0, w: 170, h: 118, index: -1 } }
        dragging = true; shownAt = ""; dropIndex = -1; root.picture = null
        if (tile.fresh) freshId = DeskWidgets.freeId()
        hold()
        move(x, y)
    }
    function moveTile(x, y) {
        const t = held.tile, s = spots.slice().reverse().find(s => holds(s.area, x, y, 16))
        landing = null
        if (!s) {
            target = ""; refused = false
            show("off", {})
            if (t.hare) { word = "it lives on the desktop"; return }
            const k = DeskWidgets.kindOf(t.widget)
            if (!k) { word = "onto a panel"; return }
            word = ""
            const at = { x: Math.max(0, Math.min(width - k.w, x - k.w / 2)), y: Math.max(0, Math.min(height - k.h, y - k.h / 2)), w: k.w, h: k.h }
            landing = DeskWidgets.snapRect("", at, screenName, width, height)
            return
        }
        const name = (s.id === "bar" ? t.bar : t.block) || ""
        target = s.id
        if (name === "" || !DeskWidgets.accepts(s.id, name, "")) { refused = true; word = t.widget && !t.block && !t.bar || t.hare ? "this one stands on the desktop" : s.id === "dock" ? "the dock does not hold this" : s.id === "bar" ? "only a panel of your own holds this" : "only the bar holds this"; show("refused", {}); return }
        if (held.block.name !== name) held = Object.assign({}, held, { block: Object.assign({}, held.block, { name: name }) })
        moveBlock(x, y)
    }
    function movePlace(x, y) {
        const t = held.tile, far = { left: x, right: width - x, top: y, bottom: height - y }
        const edge = Object.keys(far).reduce((a, b) => far[b] < far[a] ? b : a), near = far[edge] < Math.min(width, height) * 0.3
        if (t.back) { target = near ? edge : ""; word = near ? "let go and it is back" : ""; show(near ? "back" : "none", near ? (t.back === "bar" ? { barOff: false } : { dockStyle: "floating", desktopLayout: Config.desktopLayout === "separate" ? "separate" : "panel+dock" }) : {}); return }
        target = near ? edge : ""; word = near ? edgeWords[edge] : "to an edge of the screen"
        if (!near) { show("none", {}); return }
        const side = edge === "left" || edge === "right", u = side ? y / height : x / width, align = u < 1 / 3 ? "start" : u > 2 / 3 ? "end" : "center"
        show(edge + align, { userPanels: (DeskWidgets.was("userPanels") || []).concat([{ id: freshId, edge: edge, float: true, align: align, hide: "never", reserve: false, blocks: t.fresh === "full" ? DeskWidgets.panelDefaults[edge].slice() : [] }]) })
    }
    property string freshId: ""
    function drop(keep) {
        if (!dragging) return
        if (waiting) { after = { keep: keep }; return }
        const h = held, land = landing
        landing = null
        if (keep && h.what === "tile" && target === "") {
            finish(false)
            if (h.tile.hare) DeskWidgets.setSetting("desktopHare", true)
            else if (land) DeskWidgets.add(h.tile.widget, screenName, land.x, land.y)
            return
        }
        const on = target, was = shownAt
        if (finish(keep) && keep) {
            if (h.what === "newpanel" && !h.tile.back) DeskWidgets.selected = "panel:" + freshId
            else if (h.what === "newpanel") DeskWidgets.selected = h.tile.back
            else if ((h.what === "block" || h.what === "tile") && on !== "") {
                DeskWidgets.selected = on === "bar" || on === "dock" ? on : "panel:" + on
                DeskWidgets.block = { panel: on, name: h.block.name, index: on === "bar" ? -1 : dropIndex }
            }
        }
    }
    function finish(keep) {
        dragging = false
        held = null; picture = null; target = ""; word = ""; refused = false
        return DeskWidgets.settle(keep)
    }
    // the same thing is tried once, however many times the pointer moves over it
    function show(key, values) { if (key === shownAt) return; shownAt = key; DeskWidgets.tryOut(values || {}); Qt.callLater(look) }

    function move(x, y) {
        here = Qt.point(x, y)
        if (waiting) return
        if (held.what === "block") moveBlock(x, y)
        else if (held.what === "panel") movePanel(x, y)
        else if (held.what === "tile") moveTile(x, y)
        else if (held.what === "newpanel") movePlace(x, y)
        else pull(x, y)
    }
    function moveBlock(x, y) {
        const b = held.block, name = b.name
        // Where a panel is while the drag shortens or lengthens it: a little more than it, so it does not slip from under the pointer
        const s = spots.slice().reverse().find(s => holds(s.area, x, y, 16))
        refused = !!s && !DeskWidgets.accepts(s.id, name, held.id)
        target = s ? s.id : ""
        if (!s) { word = ""; show("off", DeskWidgets.placed(held.id, name, b.index || 0, "", {})); return }
        if (refused) { word = s.id === "dock" ? "the dock does not hold this" : "only the bar holds this"; show("refused", {}); return }
        const up = upright(s.id), cells = up && s.id === "bar", p = cells ? BarLayout.readAt(s.blocks, s.area, x, y) : up ? y : x
        const mine = r => r.name === name && (s.id === "bar" || s.id !== held.id || r.index === dropIndex)
        const along = r => cells ? Object.assign({ name: r.name, index: r.index }, BarLayout.read(r, s.area)) : ({ name: r.name, index: r.index, a: up ? r.y : r.x, b: up ? r.y + r.h : r.x + r.w })
        if (s.id === "bar") {
            const row = s.blocks.filter(r => !r.middle && !mine(r)).map(along), mid = s.blocks.filter(r => r.middle && !mine(r)).map(along)
            const c = up ? s.area.y + s.area.h / 2 : s.area.x + s.area.w / 2, w = up ? b.h : b.w
            const from = mid.length ? Math.min(...mid.map(r => r.a)) : c, to = mid.length ? Math.max(...mid.map(r => r.b)) : c
            const free = !row.some(r => r.a < to + w / 2 + 10 && r.b > from - w / 2 - 10)
            if (free && p > from - Math.max(50, w) && p < to + Math.max(50, w)) {
                const named = mid.filter(r => BarLayout.middle(DeskWidgets.was("barMiddle")).indexOf(r.name) >= 0)
                const i = BarLayout.placeIn(named, p).index
                word = "the middle of the bar"
                show("middle " + i, DeskWidgets.placed(held.id, name, b.index || 0, "bar", { middle: i }))
                return
            }
            const at = BarLayout.placeIn(row, p)
            word = s.id !== held.id ? "onto the bar" : ""
            show("bar " + JSON.stringify(at), DeskWidgets.placed(held.id, name, b.index || 0, "bar", at))
            return
        }
        // a panel of your own or the dock: by the number of what stands before it (the dock's applications are a list of their own)
        const app = name.startsWith("app:")
        const others = s.blocks.filter(r => (s.id !== "dock" || r.name.startsWith("app:") === app) && !mine(r)).map(along)
        const i = BarLayout.placeIn(others, p).index
        dropIndex = i
        word = s.id === held.id ? "" : s.id === "dock" ? "into the dock" : "onto this panel"
        show(s.id + " " + i, DeskWidgets.placed(held.id, name, b.index || 0, s.id, { index: i }))
    }
    property int dropIndex: -1                   // where the carried block stands now on a panel that counts them

    readonly property var edgeWords: ({ top: "top edge", bottom: "bottom edge", left: "left edge", right: "right edge" })
    function edgesOf(id) { return id === "dock" ? ["bottom", "right"] : ["top", "bottom", "left", "right"] }
    function movePanel(x, y) {
        const id = held.id, far = { left: x, right: width - x, top: y, bottom: height - y }
        const edge = edgesOf(id).reduce((a, b) => far[b] < far[a] ? b : a)
        const near = far[edge] < Math.min(width, height) * 0.3
        target = near ? edge : ""
        word = near ? edgeWords[edge] : ""
        if (!near) { show("none", {}); return }
        if (id === "bar") show(edge, edge === DeskWidgets.was("barPosition") ? {} : DeskWidgets.barSettings({ edge: edge }))
        else if (id === "dock") show(edge, edge === startEdge ? {} : DeskWidgets.dockSettings({ edge: edge }))
        else {
            const side = edge === "left" || edge === "right", t = side ? y / height : x / width
            const align = t < 1 / 3 ? "start" : t > 2 / 3 ? "end" : "center"
            show(edge + align, { userPanels: DeskWidgets.was("userPanels").map(p => p.id === id ? Object.assign({}, p, { edge: edge, align: p.float ? align : p.align }) : p) })
        }
    }
    property string startEdge: ""

    function pull(x, y) {
        const id = held.id, s = spot(id), up = upright(id), e = edgeOf(id)
        if (!s) return
        const p = up ? y : x, all = up ? height : width
        if (held.what === "thick") {
            const d = e === "top" ? y - start.y : e === "bottom" ? start.y - y : e === "left" ? x - start.x : start.x - x
            const v = held.size + d / Config.uiScaleFactor
            if (id === "dock") { const n = Math.max(20, Math.min(72, Math.round(v))); word = String(n); show("icon" + n, { dockIconSize: n }) }
            else if (id === "bar" && up) {                     // past 120 it opens out into the wide one
                const n = Math.round(v), w = n >= 120 ? Math.max(180, Math.min(320, n)) : Math.max(48, Math.min(84, n))
                word = (n >= 120 ? "wide: with names" : "narrow: pictures"); show("side" + w, { barSideWidth: w })
            }
            else if (id === "bar") { const n = Math.max(24, Math.min(80, Math.round(v))); word = String(n); show("high" + n, { barHeight: n }) }
            else { const n = Math.max(32, Math.min(120, Math.round(v))); word = String(n); show("size" + n, { userPanels: DeskWidgets.was("userPanels").map(q => q.id === id ? Object.assign({}, q, { size: n }) : q) }) }
        } else if (id === "bar") {
            const h = s.holder, v = BarLayout.pulled(DeskWidgets.was("barSpan"), held.what, p - h.inset, h.room, h.holds)
            word = Math.round(v[1] - v[0]) + "%"
            show("span" + v, { barSpan: v })
        } else {
            const q = DeskWidgets.panel(id), align = q.float ? q.align : "center"
            const long = align === "start" ? p : align === "end" ? all - p : 2 * Math.abs(p - all / 2)
            const n = Math.max(5, Math.min(100, Math.round(long / all * 100)))
            word = n + "%"
            show("len" + n, { userPanels: DeskWidgets.was("userPanels").map(q => q.id === id ? Object.assign({}, q, { len: n, float: true }) : q) })
        }
    }

    // ---------------------------------------------------------------- what is drawn
    // the free edges, while a panel is carried
    Repeater {
        model: root.dragging && root.held && root.held.what === "panel" ? root.edgesOf(root.held.id) : root.dragging && root.held && root.held.what === "newpanel" && !root.held.tile.back ? root.edgesOf("") : []
        EditDashes {
            required property string modelData
            readonly property bool side: modelData === "left" || modelData === "right"
            readonly property int deep: Math.max(32, Config.barHeight)
            visible: modelData !== root.target
            ink: Theme.fgDim; thick: 2
            x: modelData === "right" ? root.width - deep - 6 : side ? 6 : deep + 24
            y: modelData === "bottom" ? root.height - deep - 6 : side ? deep + 24 : 6
            width: side ? deep : root.width - 2 * (deep + 24)
            height: side ? root.height - 2 * (deep + 24) : deep
        }
    }
    Repeater {
        model: root.spots
        Item {
            id: one
            required property var modelData
            readonly property string panelId: modelData.id
            readonly property bool picked: DeskWidgets.selected === (panelId === "bar" || panelId === "dock" ? panelId : "panel:" + panelId)
            readonly property bool lit: picked || (root.dragging ? root.target === panelId || (!!root.held && root.held.id === panelId) : !!area.hit && area.hit.id === panelId)
            x: modelData.area.x; y: modelData.area.y; width: modelData.area.w; height: modelData.area.h
            Rectangle {
                anchors.fill: parent; anchors.margins: -2
                color: "transparent"
                radius: Theme.radius > 0 ? Theme.radius + 2 : 0
                border.width: one.lit ? 2 : 1
                border.color: one.lit ? root.ink : Theme.fgDim
            }
            Repeater {
                model: one.modelData.blocks
                Item {
                    id: cell
                    required property var modelData
                    readonly property bool carried: root.dragging && !!root.held && (root.held.what === "block" || (root.held.what === "tile" && root.target === one.panelId && !root.refused)) && root.held.block.name === modelData.name
                        && (one.panelId === "bar" || (one.panelId === root.target && modelData.index === root.dropIndex))
                    readonly property bool hot: !root.dragging && !!area.hit && area.hit.what === "block" && area.hit.id === one.panelId && area.hit.block.name === modelData.name && area.hit.block.index === modelData.index
                    x: modelData.x - one.x; y: modelData.y - one.y; width: modelData.w; height: modelData.h
                    EditDashes { anchors.fill: parent; visible: !cell.carried; ink: cell.hot ? root.ink : Theme.alpha(Theme.fg, 0.35) }
                    readonly property bool chosen: !root.dragging && !!DeskWidgets.block && DeskWidgets.block.panel === one.panelId && DeskWidgets.block.name === modelData.name && (one.panelId === "bar" || DeskWidgets.block.index === modelData.index)
                    Rectangle { anchors.fill: parent; visible: cell.chosen; color: Theme.alpha(root.ink, 0.14); border.width: 2; border.color: root.ink }
                    // the place kept for what is carried
                    Rectangle {
                        anchors.fill: parent; visible: cell.carried
                        color: Qt.tint(Theme.bg, Theme.alpha(root.ink, 0.18)); border.width: 2; border.color: root.ink
                    }
                }
            }
            // the grips: at the ends its length, on the inner edge its thickness
            Repeater {
                model: one.lit && (!root.dragging || (root.held && ["from", "to", "thick"].indexOf(root.held.what) >= 0)) ? one.panelId === "dock" ? ["thick"] : ["from", "to", "thick"] : []
                Rectangle {
                    required property string modelData
                    readonly property bool up: root.upright(one.panelId)
                    readonly property string e: root.edgeOf(one.panelId)
                    readonly property bool end: modelData !== "thick"
                    readonly property bool flat: end === up                     // it lies along the x axis
                    color: root.ink
                    radius: Theme.radius > 0 ? 3 : 0
                    width: flat ? 48 : 6; height: flat ? 6 : 48
                    x: end ? (up ? (one.width - width) / 2 : modelData === "from" ? -4 : one.width - 2)
                        : up ? (e === "left" ? one.width - 2 : -4) : (one.width - width) / 2
                    y: end ? (up ? (modelData === "from" ? -4 : one.height - 2) : (one.height - height) / 2)
                        : up ? (one.height - height) / 2 : e === "top" ? one.height - 2 : -4
                    Component.onCompleted: if (end && !up && height > one.height) height = one.height
                }
            }
        }
    }

    // one area for all of it: a drag goes on whatever happens to the panels under it
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        property var hit: null
        cursorShape: root.dragging ? Qt.ClosedHandCursor : !hit ? Qt.ArrowCursor
            : hit.what === "block" || hit.what === "panel" ? Qt.OpenHandCursor
            : (hit.what === "thick") === root.upright(hit.id) ? Qt.SizeHorCursor : Qt.SizeVerCursor
        onPositionChanged: ev => {
            if (!pressed) { hit = root.under(ev.x, ev.y); return }
            if (!hit) return
            if (!root.dragging) {
                if (Math.hypot(ev.x - root.start.x, ev.y - root.start.y) < 6) return
                root.take(hit)
            }
            root.move(ev.x, ev.y)
        }
        onExited: if (!pressed) hit = null
        onPressed: ev => {
            hit = root.under(ev.x, ev.y)
            if (!hit) { ev.accepted = false; return }
            root.start = Qt.point(ev.x, ev.y)
            root.startEdge = root.edgeOf(hit.id)
            root.dropIndex = hit.what === "block" && hit.block.index !== undefined ? hit.block.index : -1
            if (hit.what === "thick") hit.size = hit.id === "dock" ? Config.baseDockIconSize : hit.id === "bar" ? (root.upright("bar") ? root.spot("bar").area.w / Config.uiScaleFactor : Config.baseBarHeight) : (DeskWidgets.panel(hit.id).size || Math.max(32, Config.baseBarHeight))
        }
        onReleased: { if (root.dragging) root.drop(true); else if (hit) root.chosen(hit.id, hit.what === "block" ? { panel: hit.id, name: hit.block.name, index: hit.block.index === undefined ? -1 : hit.block.index } : null); hit = null }
        onCanceled: { root.drop(false); hit = null }
    }

    // what is carried, under the pointer
    Item {
        id: ghost
        visible: root.dragging && !!root.picture
        readonly property bool whole: !!root.held && root.held.what === "panel"
        readonly property var from: root.held ? (whole ? root.held.area : root.held.block) : null
        readonly property bool tile: !!root.held && (root.held.what === "tile" || root.held.what === "newpanel")
        readonly property real by: whole ? 0.5 : tile ? 0.7 : 1.15
        width: from ? from.w * by : 0; height: from ? from.h * by : 0
        x: root.here.x - (whole ? Math.min(width / 2, 60) : width / 2); y: root.here.y - (whole ? 20 : height / 2) + (whole ? 0 : 6)
        rotation: whole ? -2 : 0
        transformOrigin: Item.TopLeft
        Rectangle { anchors.fill: parent; anchors.margins: -3; color: Theme.aeroBar && root.held && root.held.what === "block" ? Qt.alpha(Qt.darker(Config.glassTint, 1.7), 0.96) : Theme.bg;   // a dark glass bar has light ink
             border.width: 1; border.color: root.refused ? Theme.critical : root.ink }
        Image { anchors.fill: parent; source: root.picture ? root.picture.url : ""; cache: false; smooth: true }
    }
    // a word beside it: where it would stand, or how long and how thick it is now
    Rectangle {
        visible: root.dragging && root.word !== ""
        color: root.refused ? Theme.critical : root.ink
        width: said.implicitWidth + 18; height: said.implicitHeight + 8
        x: Math.max(8, Math.min(root.width - width - 8, root.here.x + 34)); y: Math.max(8, Math.min(root.height - height - 8, root.here.y + 26))
        Txt { id: said; anchors.centerIn: parent; text: root.word; color: root.refused ? Theme.onCritical : Theme.onAccent; font.bold: true }
    }
    // where a widget of the shelf would lie on the desktop
    Rectangle {
        visible: root.dragging && !!root.landing
        x: root.landing ? root.landing.x : 0; y: root.landing ? root.landing.y : 0; width: root.landing ? root.landing.w : 0; height: root.landing ? root.landing.h : 0
        z: -1
        color: Theme.alpha(root.ink, 0.12); border.width: 2; border.color: root.ink
    }
    // off every panel
    Rectangle {
        visible: root.dragging && !!root.held && root.held.what === "block" && root.target === ""
        color: Theme.surface; border.width: 1; border.color: Theme.critical
        width: offRow.implicitWidth + 32; height: offRow.implicitHeight + 24
        x: Math.max(8, Math.min(root.width - width - 8, root.here.x + 34)); y: Math.max(8, Math.min(root.height - height - 8, root.here.y + 26))
        Row {
            id: offRow
            anchors.centerIn: parent; spacing: 14
            Txt { anchors.verticalCenter: parent.verticalCenter; text: Theme.g(0xF01B4); color: Theme.critical; font.pixelSize: Theme.fontLarge + 4 }
            Column {
                Txt { text: "let go here and it is taken off" }
                Txt { text: "Ctrl+Z brings it back"; color: Theme.fgDim }
            }
        }
    }
}
