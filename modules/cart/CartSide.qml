// CartSide.qml — CART's menu at the side (Open work 7.7): a column over the right edge of the screen, for the quick menu
// (volume, brightness, performance profile, sleep, leave), a game's gamescope choice and the question before sleep.
// Up and down walk the rows, left and right change a value, A does the row, B closes. The mouse: a click does the
// row, the arrows at a value change it.
//
// The screen (CartScreen.qml) gives the rows: [{ k, label, value, adjust }] and acts on them; this only draws.
import QtQuick
import qs.config
import qs.services

Rectangle {
    id: root
    property real u: 1
    property string title: ""
    property string kicker: ""
    property var rows: []
    property int current: 0
    signal pick(int index)
    signal change(int index, int by)

    width: 520 * u
    color: Theme.lightInk ? Qt.tint(Qt.darker(Theme.bg, 1.9), Qt.rgba(0, 0, 0, 0.25)) : Theme.bgAlt
    // a hair of the accent along the inner edge
    Rectangle { width: Math.max(2, 3 * root.u); height: parent.height; color: Theme.accent }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }      // clicks here do not reach the tiles below

    Column {
        x: 48 * root.u; y: 70 * root.u
        width: parent.width - 96 * root.u
        spacing: 6 * root.u
        Text {
            textFormat: Text.PlainText
            text: root.kicker
            visible: text !== ""
            color: Theme.accent
            font.family: CartStyle.face; font.pixelSize: Math.round(15 * root.u); font.weight: Font.DemiBold
            font.letterSpacing: 2.4 * root.u
        }
        Text {
            width: parent.width
            textFormat: Text.PlainText
            text: root.title
            color: Theme.fg
            elide: Text.ElideRight
            font.family: CartStyle.face; font.pixelSize: Math.round(46 * root.u); font.weight: Font.ExtraLight
            bottomPadding: 26 * root.u
        }
        Repeater {
            model: root.rows
            Rectangle {
                id: rowFace
                required property var modelData
                required property int index
                readonly property bool on: index === root.current
                width: parent.width
                height: 74 * root.u
                color: on ? Theme.accent : "transparent"
                opacity: modelData.off ? 0.45 : 1
                Text {
                    anchors { left: parent.left; leftMargin: 20 * root.u; verticalCenter: parent.verticalCenter }
                    width: parent.width * 0.5
                    textFormat: Text.PlainText
                    text: rowFace.modelData.label
                    color: rowFace.on ? Theme.onAccent : Theme.fg
                    elide: Text.ElideRight
                    font.family: CartStyle.face; font.pixelSize: Math.round(26 * root.u); font.weight: Font.Light
                }
                MouseArea { anchors.fill: parent; onClicked: root.pick(rowFace.index) }
                Row {
                    anchors { right: parent.right; rightMargin: 14 * root.u; verticalCenter: parent.verticalCenter }
                    spacing: 6 * root.u
                    visible: rowFace.modelData.value !== undefined && rowFace.modelData.value !== ""
                    Text {
                        visible: !!rowFace.modelData.adjust
                        text: "‹"
                        color: rowFace.on ? Theme.onAccent : Theme.fg
                        font.family: CartStyle.face; font.pixelSize: Math.round(30 * root.u)
                        MouseArea { anchors.fill: parent; anchors.margins: -10 * root.u; onClicked: root.change(rowFace.index, -1) }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        textFormat: Text.PlainText
                        text: String(rowFace.modelData.value === undefined ? "" : rowFace.modelData.value)
                        color: rowFace.on ? Theme.onAccent : Theme.fg
                        opacity: 0.85
                        font.family: CartStyle.face; font.pixelSize: Math.round(19 * root.u)
                    }
                    Text {
                        visible: !!rowFace.modelData.adjust
                        text: "›"
                        color: rowFace.on ? Theme.onAccent : Theme.fg
                        font.family: CartStyle.face; font.pixelSize: Math.round(30 * root.u)
                        MouseArea { anchors.fill: parent; anchors.margins: -10 * root.u; onClicked: root.change(rowFace.index, 1) }
                    }
                }
            }
        }
    }
    Flow {
        x: 48 * root.u
        anchors { bottom: parent.bottom; bottomMargin: 40 * root.u }
        width: parent.width - 96 * root.u
        spacing: 18 * root.u
        Repeater {
            model: Cart.pad !== ""
                ? [{ k: "\u25b2\u25bc", t: "choose" }, { k: "\u25c0\u25b6", t: "change" }, { k: "A", t: "do" }, { k: "B", t: "close" }]
                : [{ k: "\u2191\u2193", t: "choose" }, { k: "\u2190\u2192", t: "change" }, { k: "Enter", t: "do" }, { k: "Esc", t: "close" }]
            CartHint {
                required property var modelData
                u: root.u
                key: modelData.k
                label: modelData.t
            }
        }
    }
}
