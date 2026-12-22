// CartKeyboard.qml — CART's keyboard on screen (Open work 7.7), for the search and any text field CART has, worked from
// the couch: the D-pad moves between the keys, A types the one under the focus, B rubs out, X is a space, Start is done,
// LB is shift. The mouse works too: a click types the key. Up from the top row hands the focus back to the screen
// (leaveUp), so the tiles above can be reached.
//
// It only says what was pressed (typed, erase, done); the field that owns it keeps the text.
import QtQuick
import qs.config
import qs.services

Item {
    id: root
    property real u: 1
    property bool active: true            // has the focus: the focused key is lit
    readonly property bool shift: Cart.oskShift          // the focus and shift live in Cart, so a reload of the shell keeps them
    signal typed(string text)
    signal erase()
    signal done()
    signal leaveUp()

    // each key: its face, its width in tenths of the row, and what it does (a letter types itself)
    readonly property var rows: [
        "1234567890".split("").map(c => ({ t: c, w: 1 })),
        "qwertyuiop".split("").map(c => ({ t: c, w: 1 })),
        "asdfghjkl'".split("").map(c => ({ t: c, w: 1 })),
        "zxcvbnm,.-".split("").map(c => ({ t: c, w: 1 })),
        [{ t: "shift", w: 2, k: "shift" }, { t: "space", w: 4, k: "space" }, { t: "⌫", w: 2, k: "erase" }, { t: "done", w: 2, k: "done" }]
    ]
    readonly property int row: Cart.oskRow
    readonly property int col: Cart.oskCol
    readonly property var cur: rows[row][col]
    function face(key) { return !key.k && shift ? key.t.toUpperCase() : key.t }
    readonly property string current: cur ? (cur.k || face(cur)) : ""
    onCurrentChanged: Cart.oskKey = current
    Component.onCompleted: Cart.oskKey = current

    function reset() { Cart.oskRow = 1; Cart.oskCol = 0; Cart.oskShift = false }
    function go(r, c) { Cart.oskRow = r; Cart.oskCol = c }
    function centre(r, c) {
        let x = 0
        for (let i = 0; i < c; i++) x += rows[r][i].w
        return x + rows[r][c].w / 2
    }
    function nearest(r, x) {
        let best = 0, d = 1e9
        for (let i = 0; i < rows[r].length; i++) {
            const dd = Math.abs(centre(r, i) - x)
            if (dd < d) { d = dd; best = i }
        }
        return best
    }
    function press(key) {
        if (!key) return
        switch (key.k || "") {
        case "shift": Cart.oskShift = !shift; break
        case "space": typed(" "); break
        case "erase": erase(); break
        case "done": done(); break
        default: typed(face(key)); if (shift) Cart.oskShift = false
        }
    }
    // a word from the pad or the keys; false when it is not the keyboard's (the screen acts on it then)
    function act(word) {
        switch (word) {
        case "left": go(row, (col - 1 + rows[row].length) % rows[row].length); return true
        case "right": go(row, (col + 1) % rows[row].length); return true
        case "up":
            if (row === 0) { leaveUp(); return true }
            go(row - 1, nearest(row - 1, centre(row, col)))
            return true
        case "down":
            if (row < rows.length - 1) go(row + 1, nearest(row + 1, centre(row, col)))
            return true
        case "accept": press(cur); return true
        case "back": erase(); return true
        case "x": typed(" "); return true
        case "menu": done(); return true
        case "prev": Cart.oskShift = !shift; return true
        }
        return false
    }

    readonly property real keyH: 64 * u
    readonly property real gap: 8 * u
    implicitHeight: rows.length * keyH + (rows.length - 1) * gap
    Column {
        anchors.fill: parent
        spacing: root.gap
        Repeater {
            model: root.rows.length
            Row {
                id: rowItem
                required property int index
                readonly property int r: index
                spacing: root.gap
                Repeater {
                    model: root.rows[rowItem.r]
                    Rectangle {
                        id: keyFace
                        required property var modelData
                        required property int index
                        readonly property bool on: root.active && root.row === rowItem.r && root.col === index
                        readonly property bool held: modelData.k === "shift" && root.shift
                        width: modelData.w * (root.width - 9 * root.gap) / 10 + (modelData.w - 1) * root.gap
                        height: root.keyH
                        color: on ? Theme.accent : held ? Qt.tint(Theme.bg, Qt.rgba(1, 1, 1, 0.22)) : Qt.tint(Theme.bg, Qt.rgba(1, 1, 1, 0.09))
                        Text {
                            anchors.centerIn: parent
                            textFormat: Text.PlainText
                            text: root.face(keyFace.modelData)
                            color: keyFace.on ? Theme.onAccent : Theme.fg
                            font.family: CartStyle.face
                            font.pixelSize: Math.round((keyFace.modelData.k ? 20 : 28) * root.u)
                            font.weight: Font.Light
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { root.go(rowItem.r, keyFace.index); root.press(keyFace.modelData) }
                        }
                    }
                }
            }
        }
    }
}
