// DesktopEditor.qml — the desktop's edit mode (ROADMAP Open work 7.1, 7.2, 244), one overlay per screen while
// DeskWidgets.editing: the desktop menu's "Edit Desktop…" opens it. You act on the thing itself:
//
//   EditGrab.qml    the bar, the dock, your panels and their blocks, dragged where they stand; the grips
//   EditStrip.qml   beside the selected panel: small pictures of what it does (hides, floats, in pieces, a copy, away)
//   EditShelf.qml   at the bottom: everything that can be put on a panel or the desktop, as it looks now
//   here            the widgets on the desktop: drag to move, a corner to resize (they snap to a 24 px grid and to
//                   each other, freely with Shift held)
//
// The keyboard does the same: Tab goes through panels, blocks and widgets, the arrows move what is selected, Delete takes it
// away, letters look for something on the shelf and Enter puts it, Ctrl+Z undoes, Esc is done. Every change is a setting
// like any other (services/DeskWidgets.qml).
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    required property var modelData
    screen: modelData
    readonly property string screenName: modelData ? modelData.name : ""
    readonly property bool home: DeskWidgets.editScreen === screenName || (modelData === Quickshell.screens[0] && !Quickshell.screens.some(s => s.name === DeskWidgets.editScreen))
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.namespace: "zoria-desktop-edit"
    WlrLayershell.keyboardFocus: home ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.OnDemand

    readonly property color ink: Theme.accent
    property var guideX: []
    property var guideY: []

    // room for a widget that was clicked, not dragged
    function freeSpot(kind) {
        const k = DeskWidgets.kindOf(kind)
        const taken = DeskWidgets.items.filter(w => DeskWidgets.shownOn(screenName, w)).concat(grab.spots.map(s => s.area), shelf.visible ? [{ x: shelf.x, y: shelf.y, w: shelf.width, h: shelf.height }] : [])
        for (let y = 96; y + k.h < height - 24; y += DeskWidgets.grid)
            for (let x = 72; x + k.w < width - 24; x += DeskWidgets.grid)
                if (!taken.some(o => x < o.x + o.w + 12 && x + k.w + 12 > o.x && y < o.y + o.h + 12 && y + k.h + 12 > o.y)) return { x, y }
        return { x: 72 + taken.length * 24, y: 96 + taken.length * 24 }
    }
    // a tile of the shelf that was clicked: onto the selected panel if that can hold it, else where it can be
    function put(tile) {
        if (!tile) return
        if (tile.layout) { DeskWidgets.applyLayout(tile.layout); return }
        if (tile.wallpaper) { DeskWidgets.leave(); if (Panels.off("scrim")) Settings.openDomain("WALLPAPER"); else Panels.setOpen("scrim", true); return }
        if (tile.hare) { DeskWidgets.setSetting("desktopHare", true); return }
        if (tile.back) { DeskWidgets.bringBack(tile.back); return }
        if (tile.fresh) {
            const free = ["bottom", "left", "right", "top"].filter(e => !DeskWidgets.panels.some(p => p.edge === e))
            DeskWidgets.addPanel(free[0] || "left", tile.fresh === "empty" ? "empty" : "side")
            return
        }
        const sel = DeskWidgets.selected, on = sel === "bar" || sel === "dock" ? sel : sel.startsWith("panel:") ? sel.slice(6) : ""
        const name = (on === "bar" ? tile.bar : tile.block) || "", s = on !== "" ? grab.spot(on) : null
        const there = !!s && s.blocks.some(b => b.name === name) && name !== "spacer" && name !== "separator"
        if (s && name !== "" && !there && DeskWidgets.accepts(on, name, "")) {
            const last = s.blocks.filter(b => !b.middle && !b.name.startsWith("app:")).length
            DeskWidgets.place("", name, -1, on, on === "bar" ? { after: "session" } : { index: last })
            DeskWidgets.block = { panel: on, name: name, index: on === "bar" ? -1 : last }
        } else if (tile.widget) { const p = freeSpot(tile.widget); DeskWidgets.add(tile.widget, screenName, p.x, p.y) }
        else if (tile.bar && DeskWidgets.barShown && Config.barModules.indexOf(tile.bar) < 0) { DeskWidgets.place("", tile.bar, -1, "bar", { after: "session" }); DeskWidgets.selected = "bar" }
    }
    // everything Tab goes through: the panels with their blocks, then the widgets
    function around(by) {
        const all = []
        for (const s of grab.spots) {
            const sel = s.id === "bar" || s.id === "dock" ? s.id : "panel:" + s.id, up = grab.upright(s.id)
            all.push({ sel: sel, block: null })
            for (const b of s.blocks.filter(b => b.name !== "tasks").sort((x, y) => up ? x.y - y.y : x.x - y.x)) all.push({ sel: sel, block: { panel: s.id, name: b.name, index: b.index === undefined ? -1 : b.index } })
        }
        for (const w of DeskWidgets.items) if (DeskWidgets.shownOn(screenName, w)) all.push({ sel: w.id, block: null })
        if (!all.length) return
        const i = all.findIndex(x => x.sel === DeskWidgets.selected && JSON.stringify(x.block) === JSON.stringify(DeskWidgets.block))
        const n = all[i < 0 ? (by > 0 ? 0 : all.length - 1) : (i + by + all.length) % all.length]
        DeskWidgets.selected = n.sel
        DeskWidgets.block = n.block
    }
    function arrow(dx, dy, fine) {
        const w = DeskWidgets.item(DeskWidgets.selected)
        if (w) {
            const by = fine ? 1 : DeskWidgets.grid
            DeskWidgets.commit(w.id, { x: Math.max(0, Math.min(width - w.w, w.x + dx * by)), y: Math.max(0, Math.min(height - w.h, w.y + dy * by)) })
            return
        }
        if (DeskWidgets.block) {
            const up = grab.upright(DeskWidgets.block.panel), by = up ? dy : dx
            if (by !== 0) DeskWidgets.stepBlock(by)
            return
        }
        const sel = DeskWidgets.selected, id = sel.startsWith("panel:") ? sel.slice(6) : sel, edge = dx < 0 ? "left" : dx > 0 ? "right" : dy < 0 ? "top" : "bottom"
        if (id !== "" && grab.edgesOf(id).indexOf(edge) >= 0 && grab.edgeOf(id) !== edge) DeskWidgets.setPanel(id, { edge: edge })
    }
    function removeSelected() {
        const sel = DeskWidgets.selected
        if (DeskWidgets.block) DeskWidgets.dropBlock()
        else if (DeskWidgets.item(sel)) DeskWidgets.remove(sel)
        else if (sel !== "") DeskWidgets.takeAway(sel.startsWith("panel:") ? sel.slice(6) : sel)
    }

    Item {
        id: keys
        anchors.fill: parent
        focus: true
        Keys.onPressed: ev => {
            const k = ev.key, ctrl = ev.modifiers & Qt.ControlModifier
            ev.accepted = true
            if (k === Qt.Key_Escape) { if (grab.dragging) grab.drop(false); else if (shelf.search !== "") shelf.search = ""; else DeskWidgets.leave() }
            else if (grab.dragging) return
            else if (k === Qt.Key_Z && ctrl) DeskWidgets.undo()
            else if (k === Qt.Key_Tab) root.around(1)
            else if (k === Qt.Key_Backtab) root.around(-1)
            else if (k === Qt.Key_Left) root.arrow(-1, 0, ev.modifiers & Qt.ShiftModifier)
            else if (k === Qt.Key_Right) root.arrow(1, 0, ev.modifiers & Qt.ShiftModifier)
            else if (k === Qt.Key_Up) root.arrow(0, -1, ev.modifiers & Qt.ShiftModifier)
            else if (k === Qt.Key_Down) root.arrow(0, 1, ev.modifiers & Qt.ShiftModifier)
            else if ((k === Qt.Key_Return || k === Qt.Key_Enter) && shelf.search !== "") { const t = shelf.found[0]; shelf.search = ""; root.put(t) }
            else if (k === Qt.Key_Backspace && shelf.search !== "") shelf.search = shelf.search.slice(0, -1)
            else if (k === Qt.Key_Delete || k === Qt.Key_Backspace) root.removeSelected()
            else if (!ctrl && ev.text.length === 1 && ev.text >= " " && (ev.text !== " " || shelf.search !== "")) shelf.search += ev.text
            else ev.accepted = false
        }
    }
    Component.onCompleted: keys.forceActiveFocus()

    // the dimmed desktop and its grid; a click on it selects nothing
    Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.35) }
    Canvas {
        anchors.fill: parent
        visible: DeskWidgets.snap
        opacity: 0.35
        onPaint: {
            const ctx = getContext("2d"), g = DeskWidgets.grid
            ctx.reset()
            ctx.fillStyle = String(root.ink)
            for (let x = g; x < width; x += g) for (let y = g; y < height; y += g) ctx.fillRect(x, y, 1.5, 1.5)
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }
    MouseArea { anchors.fill: parent; onPressed: { DeskWidgets.selected = ""; keys.forceActiveFocus() } }

    // the bar, the dock and your own panels, taken hold of where they stand
    EditGrab {
        id: grab
        anchors.fill: parent
        screenName: root.screenName
        ink: root.ink
        onChosen: (id, block) => { DeskWidgets.selected = id === "bar" || id === "dock" ? id : "panel:" + id; DeskWidgets.block = block; keys.forceActiveFocus() }
    }

    // the widgets of this screen
    Repeater {
        model: DeskWidgets.items.filter(w => DeskWidgets.shownOn(root.screenName, w))
        Item {
            id: box
            required property var modelData
            readonly property bool picked: DeskWidgets.selected === modelData.id
            // while the pointer drags it, the box moves alone; the list is written once, when it lets go
            property var moved: null
            readonly property var r: moved || modelData
            function finish() { if (moved) { const m = moved; moved = null; DeskWidgets.commit(modelData.id, { x: m.x, y: m.y, w: m.w, h: m.h }) } }
            x: r.x; y: r.y; width: r.w; height: r.h
            z: picked ? 1 : 0
            DeskWidget { anchors.fill: parent; model: box.modelData; live: false }
            Rectangle {
                anchors.fill: parent; anchors.margins: -3
                color: "transparent"; radius: Math.max(Theme.radius, 6) + 3
                border.width: box.picked ? 2 : 1
                border.color: box.picked ? root.ink : Theme.fgDim
            }
            Txt {
                visible: box.picked
                anchors.right: parent.right; anchors.bottom: parent.top; anchors.bottomMargin: 6
                text: box.r.w + " × " + box.r.h
                color: root.ink; font.pixelSize: Theme.fontSmall
            }
            // move
            MouseArea {
                anchors.fill: parent
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property point start
                property var from
                onPressed: ev => {
                    DeskWidgets.selected = box.modelData.id
                    keys.forceActiveFocus()
                    start = mapToItem(root.contentItem, ev.x, ev.y)
                    from = { x: box.modelData.x, y: box.modelData.y, w: box.modelData.w, h: box.modelData.h }
                }
                onPositionChanged: ev => {
                    if (!pressed) return
                    DeskWidgets.snap = !(ev.modifiers & Qt.ShiftModifier)       // Shift: freely, off the grid
                    const p = mapToItem(root.contentItem, ev.x, ev.y)
                    let r = { x: from.x + p.x - start.x, y: from.y + p.y - start.y, w: from.w, h: from.h }
                    r.x = Math.max(0, Math.min(root.width - r.w, r.x)); r.y = Math.max(0, Math.min(root.height - r.h, r.y))
                    r = DeskWidgets.snapRect(box.modelData.id, r, root.screenName, root.width, root.height)
                    const g = DeskWidgets.guides(box.modelData.id, r, root.screenName, root.width, root.height)
                    root.guideX = g.x; root.guideY = g.y
                    box.moved = r
                }
                onReleased: { root.guideX = []; root.guideY = []; box.finish(); DeskWidgets.snap = true }
            }
            // resize from any corner
            Repeater {
                model: [[0, 0], [1, 0], [0, 1], [1, 1]]
                Rectangle {
                    required property var modelData
                    readonly property int sx: modelData[0]
                    readonly property int sy: modelData[1]
                    visible: box.picked
                    width: 12; height: 12
                    x: sx * box.width - 6; y: sy * box.height - 6
                    color: Theme.bg; border.width: 2; border.color: root.ink
                    MouseArea {
                        anchors.fill: parent; anchors.margins: -4
                        cursorShape: (parent.sx === parent.sy) ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                        property point start
                        property var from
                        onPressed: ev => { start = mapToItem(root.contentItem, ev.x, ev.y); from = { x: box.modelData.x, y: box.modelData.y, w: box.modelData.w, h: box.modelData.h } }
                        onPositionChanged: ev => {
                            if (!pressed) return
                            DeskWidgets.snap = !(ev.modifiers & Qt.ShiftModifier)
                            const p = mapToItem(root.contentItem, ev.x, ev.y), dx = p.x - start.x, dy = p.y - start.y
                            const m = DeskWidgets.minSize, g = DeskWidgets.snap ? DeskWidgets.grid : 1
                            let w = parent.sx ? from.w + dx : from.w - dx
                            let h = parent.sy ? from.h + dy : from.h - dy
                            w = Math.max(m, Math.round(w / g) * g); h = Math.max(m, Math.round(h / g) * g)
                            const x = parent.sx ? from.x : from.x + from.w - w
                            const y = parent.sy ? from.y : from.y + from.h - h
                            box.moved = { x, y, w, h }
                        }
                        onReleased: { box.finish(); DeskWidgets.snap = true }
                    }
                }
            }
        }
    }
    // the lines a widget being moved has snapped to
    Repeater { model: root.guideX; Rectangle { required property real modelData; x: modelData; y: 0; width: 1; height: root.height; color: Theme.live } }
    Repeater { model: root.guideY; Rectangle { required property real modelData; y: modelData; x: 0; height: 1; width: root.width; color: Theme.live } }


    // ---------------------------------------------------------------- the parts of Plasma's edit mode
    // a button of the toolbar and the sheets: an icon and words, lit when it is the one in use
    component Tool: Rectangle {
        id: tool
        property string glyph: ""
        property string text: ""
        property bool on: false
        property bool danger: false
        property bool leftAligned: false             // a row of a menu: its words from the left
        signal clicked()
        implicitWidth: toolRow.implicitWidth + 20
        implicitHeight: 32
        radius: Math.max(Theme.radius - 2, 5)
        color: on ? Qt.rgba(root.ink.r, root.ink.g, root.ink.b, 0.25) : toolTap.containsMouse ? Theme.bgRaised : "transparent"
        border.width: on ? 1 : 0; border.color: root.ink
        Row {
            id: toolRow
            anchors.verticalCenter: parent.verticalCenter
            x: tool.leftAligned ? 10 : (parent.width - width) / 2
            spacing: 7
            Txt { visible: tool.glyph !== ""; text: tool.glyph; font.pixelSize: Theme.fontNormal + 3; color: tool.danger ? Theme.critical : Theme.fg; anchors.verticalCenter: parent.verticalCenter }
            Txt { visible: tool.text !== ""; text: tool.text; color: tool.danger ? Theme.critical : Theme.fg; anchors.verticalCenter: parent.verticalCenter }
        }
        MouseArea { id: toolTap; anchors.fill: parent; hoverEnabled: true; onClicked: tool.clicked() }
    }
    component Card: Rectangle {
        radius: Theme.radius
        color: Theme.surface
        border.width: 1; border.color: Theme.line
        MouseArea { anchors.fill: parent }        // a click in it is not a click on the desktop
    }

    // ---------------------------------------------------------------- the handle beside a selected widget
    Card {
        id: handle
        readonly property var widget: DeskWidgets.item(DeskWidgets.selected)
        readonly property bool shown: !!widget && DeskWidgets.shownOn(root.screenName, widget)
        property bool editing: false
        visible: shown
        onWidgetChanged: editing = false
        readonly property bool toLeft: !!widget && widget.x + widget.w + 60 > root.width
        x: !widget ? 0 : toLeft ? widget.x - width - 10 : widget.x + widget.w + 10
        y: !widget ? 0 : widget.y
        width: hCol.implicitWidth + 12; height: hCol.implicitHeight + 12
        Column {
            id: hCol
            x: 6; y: 6; spacing: 2
            Tool { visible: !!handle.widget && (handle.widget.kind === "note" || handle.widget.kind === "folder"); glyph: Theme.g(0xF0493); on: handle.editing; onClicked: handle.editing = !handle.editing }
            Tool { glyph: Theme.g(0xF01B4); danger: true; onClicked: DeskWidgets.remove(DeskWidgets.selected) }
        }
    }
    // Configure… of a note: its text
    Card {
        visible: handle.shown && handle.editing
        x: handle.toLeft ? handle.x - width - 8 : handle.x + handle.width + 8
        y: handle.y
        width: 300; height: 150
        TextEdit {
            id: noteText
            anchors.fill: parent; anchors.margins: 12
            color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal
            wrapMode: TextEdit.Wrap; selectByMouse: true
            readonly property string stored: handle.widget && (handle.widget.kind === "note" || handle.widget.kind === "folder") ? (handle.widget.text || "") : ""
            onStoredChanged: if (!activeFocus) text = stored
            onActiveFocusChanged: if (!activeFocus && handle.widget && text !== stored) DeskWidgets.commit(handle.widget.id, { text: text })
            Keys.onEscapePressed: keys.forceActiveFocus()
        }
    }

    // ---------------------------------------------------------------- the selected panel's small pictures, and the shelf
    EditStrip {
        id: strip
        readonly property string sel: DeskWidgets.selected
        panelId: sel === "bar" || sel === "dock" ? sel : sel.startsWith("panel:") ? sel.slice(6) : ""
        readonly property var spot: panelId !== "" ? grab.spots.find(s => s.id === panelId) || null : null
        target: spot ? spot.area : null
        others: grab.spots.map(s => s.area)
        ink: root.ink
        visible: root.home && !!target && !!entry && !grab.dragging
        z: 2
    }
    EditShelf {
        id: shelf
        ink: root.ink
        // between what stands on the edges, above what stands at the bottom
        readonly property real clearLeft: Math.max(0, ...grab.spots.filter(s => grab.edgeOf(s.id) === "left").map(s => s.area.x + s.area.w))
        readonly property real clearRight: Math.max(0, ...grab.spots.filter(s => grab.edgeOf(s.id) === "right").map(s => root.width - s.area.x))
        readonly property real clearBelow: Math.max(0, ...grab.spots.filter(s => grab.edgeOf(s.id) === "bottom").map(s => root.height - s.area.y))
        readonly property bool stripThere: ["bar", "dock"].concat(DeskWidgets.userPanels.map(p => "panel:" + p.id)).some(x => x === DeskWidgets.selected && grab.edgeOf(x.replace("panel:", "")) === "bottom")
        width: Math.min(1500, root.width - clearLeft - clearRight - 48)
        x: clearLeft + (root.width - clearLeft - clearRight - width) / 2
        y: root.height - height - (stripThere ? Math.max(clearBelow + 24, root.height - strip.y + 40) : clearBelow + 24)
        visible: root.home
        opacity: grab.dragging ? 0 : 1                    // out of the way while something is carried
        Behavior on opacity { NumberAnimation { duration: Config.reducedMotion ? 0 : 120 } }
        onLifted: (tile, picture, px, py) => { keys.forceActiveFocus(); grab.lift(tile, picture, px, py) }
        onCarried: (px, py) => { if (grab.dragging) grab.move(px, py) }
        onDropped: grab.drop(true)
        onPicked: tile => { keys.forceActiveFocus(); search = ""; root.put(tile) }
    }
}
