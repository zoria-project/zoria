// ScanColumn.qml — a window's menu as a column (the "inspector" scanner style, SLAB WORKSPACE): a black title strip
// with the menu's name, grey cells each raised on its own, the key that takes it at the right edge, a triangle where a
// submenu opens beside it (Move to → Workspace), the cell under the pointer turned white. Kill stands last and asks a
// second time. Keys: Up and Down, Right opens the submenu and Left closes it, Enter takes, the letters at the right edge
// go straight to one, 1-9 move the window, Esc steps back.
import QtQuick
import qs.config
import qs.services
import qs.components

Item {
    id: menu
    property var win
    readonly property var acts: Scan.actionsFor(win)
    readonly property var order: Scan.columnOrder
    readonly property int places: Math.max(1, Math.min(10, KWin.count))
    readonly property int titleH: 22
    readonly property int rowH: 22
    readonly property int colW: 196
    readonly property int subW: 150
    readonly property int moveRow: order.indexOf(4)
    width: colW + subW + 4
    height: titleH + rowH * Math.max(order.length, moveRow + 1 + places) + 6

    property int current: -1            // a row of `order`
    property bool moving: false
    property int subCurrent: -1
    property string armed: ""

    function close() { Scan.closeMenu() }
    function choose(row) {
        const i = order[row], a = acts[i]
        if (!a || !a.enabled) return
        current = row
        if (a.more) { moving = !moving; subCurrent = moving ? 0 : -1; return }
        if (a.sure && armed !== a.key) { armed = a.key; disarm.restart(); return }
        Scan.run(a.key, win)
        close()
    }
    function moveTo(n) {
        if (!win || !acts[4].enabled || n < 1 || n > places || n === win.ws) return
        Scan.run("move", win, n)
        close()
    }
    function step(d) {
        if (moving) { subCurrent = subCurrent < 0 ? (d > 0 ? 0 : places - 1) : (subCurrent + d + places) % places; return }
        armed = ""
        let r = current < 0 ? (d > 0 ? -1 : 0) : current
        for (let n = 0; n < order.length; n++) { r = (r + d + order.length) % order.length; if (acts[order[r]].enabled) break }
        current = r
    }
    function key(ev) {
        const k = ev.key
        if (k === Qt.Key_Escape) { if (armed !== "") armed = ""; else if (moving) moving = false; else close(); return true }
        if (k === Qt.Key_Down || k === Qt.Key_Tab) { step(1); return true }
        if (k === Qt.Key_Up || k === Qt.Key_Backtab) { step(-1); return true }
        if (k === Qt.Key_Right && !moving && current === moveRow) { choose(moveRow); return true }
        if (k === Qt.Key_Left && moving) { moving = false; return true }
        if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space) {
            if (moving && subCurrent >= 0) moveTo(subCurrent + 1)
            else if (current >= 0) choose(current)
            return true
        }
        const t = String(ev.text)
        if (/^[0-9]$/.test(t)) { moveTo(t === "0" ? 10 : Number(t)); return true }
        const r = order.findIndex(i => acts[i].letter === t.toUpperCase())
        if (r >= 0) { choose(r); return true }
        return false
    }
    Timer { id: disarm; interval: 3000; onTriggered: menu.armed = "" }
    // the pointer outside the cells, from the overlay: scrolling goes down and up the column, a click puts it away
    function pointAt(x, y) {}
    function scroll(delta) { if (delta !== 0) step(delta < 0 ? 1 : -1) }
    function pick() { close() }
    function release() {}

    component Title: Rectangle {
        property string text: ""
        height: menu.titleH
        color: Theme.fg
        Txt { x: 6; anchors.verticalCenter: parent.verticalCenter; text: parent.text; color: Theme.bgAlt; font.family: Theme.fontDisplay; font.bold: true; font.pixelSize: Theme.fontSmall + 1 }
    }
    // one menu cell: raised on its own (light top and left, dark bottom and right), white while it is the current one
    component Cell: Rectangle {
        id: cell
        property string text: ""
        property string keyText: ""
        property bool more: false
        property bool enabled_: true
        property bool lit: false
        property bool checked: false
        property bool danger: false
        signal picked()
        signal hovered()
        height: menu.rowH
        color: danger ? Theme.critical : lit && enabled_ ? Theme.bgAlt : Theme.panel
        Rectangle { width: parent.width; height: 1; color: Theme.bevelLight }
        Rectangle { width: 1; height: parent.height; color: Theme.bevelLight }
        Rectangle { y: parent.height - 1; width: parent.width; height: 1; color: Theme.bevelDark }
        Rectangle { x: parent.width - 1; width: 1; height: parent.height; color: Theme.bevelDark }
        readonly property color ink: danger ? Theme.bgAlt : enabled_ ? Theme.fg : Theme.fgDim
        Txt { x: 4; anchors.verticalCenter: parent.verticalCenter; visible: cell.checked; text: "✓"; color: cell.ink; font.pixelSize: Theme.fontSmall }
        Txt {
            x: 16; anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 40; elide: Text.ElideRight
            text: cell.text; color: cell.ink; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall + 1
        }
        Txt {
            visible: !cell.more
            anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
            text: cell.keyText; color: cell.ink; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall + 1
        }
        Canvas {                                        // the submenu's triangle
            visible: cell.more
            anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
            width: 7; height: 9
            property color fill: cell.ink
            onFillChanged: requestPaint()
            onPaint: { const c = getContext("2d"); c.reset(); c.fillStyle = fill; c.beginPath(); c.moveTo(0, 0); c.lineTo(7, 4.5); c.lineTo(0, 9); c.closePath(); c.fill() }
        }
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onEntered: cell.hovered()
            onClicked: cell.picked()
        }
    }

    opacity: 1
    NumberAnimation on opacity { from: 0; to: 1; duration: Config.reducedMotion ? 0 : 70 }

    Column {
        id: main
        width: menu.colW
        Title { width: parent.width; text: "Window" }
        Repeater {
            model: menu.order
            delegate: Cell {
                required property int index
                required property int modelData
                readonly property var act: menu.acts[modelData]
                width: menu.colW
                text: menu.armed === act.key ? "Kill — once more" : (act.long || act.label) + (act.sure ? "…" : "")
                keyText: act.letter.toLowerCase()
                more: !!act.more
                enabled_: act.enabled
                checked: act.on
                lit: menu.current === index || (!!act.more && menu.moving)
                danger: menu.armed === act.key
                onHovered: { menu.current = index; if (menu.armed !== "" && menu.armed !== act.key) menu.armed = ""; if (act.more && act.enabled) { menu.moving = true; menu.subCurrent = -1 } else if (menu.moving) menu.moving = false }
                onPicked: menu.choose(index)
            }
        }
    }
    // the hard drop the slabs cast, and each column's own frame over its cells
    Rectangle { x: 4; y: 4; width: menu.colW; height: main.height; color: Theme.alpha("#000000", 0.35); z: -1 }
    Rectangle { width: menu.colW; height: main.height; color: "transparent"; border.width: 1; border.color: Theme.line; z: 2 }
    Rectangle { visible: menu.moving; x: sub.x + 4; y: sub.y + 4; width: menu.subW; height: sub.height; color: Theme.alpha("#000000", 0.35); z: -1 }
    Rectangle { visible: menu.moving; x: sub.x; y: sub.y; width: menu.subW; height: sub.height; color: "transparent"; border.width: 1; border.color: Theme.line; z: 2 }

    Column {
        id: sub
        visible: menu.moving
        x: menu.colW + 2
        y: menu.titleH + menu.rowH * menu.moveRow                 // its title beside the cell that opened it
        width: menu.subW
        Title { width: parent.width; text: "Workspace" }
        Repeater {
            model: menu.moving ? menu.places : 0
            delegate: Cell {
                required property int index
                readonly property bool here: index + 1 === (menu.win?.ws ?? 0)
                width: menu.subW
                text: "Workspace " + (index + 1)
                keyText: String((index + 1) % 10)
                enabled_: !here
                checked: here
                lit: menu.subCurrent === index
                onHovered: menu.subCurrent = index
                onPicked: menu.moveTo(index + 1)
            }
        }
    }
}
