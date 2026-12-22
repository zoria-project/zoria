// CartHint.qml — one button hint of CART: the button (round for the pad, square for a key) and what it does.
// The bottom bar of CartScreen.qml and the side menu (CartSide.qml) draw their hints with it.
import QtQuick
import qs.config
import qs.services

Row {
    id: root
    property real u: 1
    property string key: ""
    property string label: ""
    readonly property color dim: Qt.tint(Theme.fg, Qt.rgba(Theme.bg.r, Theme.bg.g, Theme.bg.b, 0.45))
    spacing: 10 * u
    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(height, keyText.implicitWidth + 16 * root.u)
        height: 30 * root.u
        radius: Cart.pad !== "" ? height / 2 : 4 * root.u
        color: "transparent"
        border.width: Math.max(1, 1.5 * root.u)
        border.color: root.dim
        Text {
            id: keyText
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: root.key
            color: Theme.fg
            font.family: CartStyle.face
            font.pixelSize: Math.round(13 * root.u)
            font.weight: Font.DemiBold
        }
    }
    Text {
        anchors.verticalCenter: parent.verticalCenter
        textFormat: Text.PlainText
        text: root.label
        color: root.dim
        font.family: CartStyle.face
        font.pixelSize: Math.round(17 * root.u)
        font.weight: Font.Light
    }
}
