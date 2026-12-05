// QuickTile.qml — one quick toggle as a tile (the tonal CONTROL, STANDARD): the icon in a disc, the name, and under it what
// it is doing now ("Connected", "Off", the network's name). On fills the tile with the accent's container and the disc with
// the accent; off is a quiet grey tile. The words under the name answer "what happens if I press it" before it is pressed.
import QtQuick
import qs.config

Rectangle {
    id: root
    property string glyph: ""
    property string title: ""
    property string subtitle: ""
    property bool on: false
    property bool compact: false           // one line: the disc beside the words (a short screen)
    signal clicked()
    implicitWidth: 130
    implicitHeight: compact ? 52 : 72
    radius: 16
    color: on ? (mouse.containsMouse ? Qt.tint(Theme.accentSoft, Theme.hoverLayer) : Theme.accentSoft)
        : mouse.pressed ? Theme.alpha(Theme.fg, 0.14) : mouse.containsMouse ? Theme.alpha(Theme.fg, 0.1) : Theme.alpha(Theme.fg, 0.055)
    opacity: enabled ? 1 : 0.45
    Behavior on color { ColorAnimation { duration: 140 } }
    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.name: title
    Accessible.checked: on
    Keys.onPressed: ev => { if (ev.key === Qt.Key_Space || ev.key === Qt.Key_Return) { root.clicked(); ev.accepted = true } }

    Rectangle {
        id: disc
        x: 10; y: root.compact ? (root.height - height) / 2 : 9
        width: 26; height: 26; radius: 13
        color: root.on ? Theme.accent : Theme.alpha(Theme.fg, 0.1)
        Behavior on color { ColorAnimation { duration: 140 } }
        Text {
            anchors.centerIn: parent
            text: root.glyph
            color: root.on ? Theme.onAccent : Theme.fg
            font.family: Theme.font
            font.pixelSize: 14
        }
    }
    Column {
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: root.compact ? 44 : 12; anchors.rightMargin: 10
        anchors.bottom: root.compact ? undefined : parent.bottom; anchors.bottomMargin: 8
        anchors.verticalCenter: root.compact ? parent.verticalCenter : undefined
        spacing: 0
        Text {
            width: parent.width
            text: root.title
            color: Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            text: root.subtitle
            color: root.on ? Theme.accent : Theme.fgDim
            font.family: Theme.font
            font.pixelSize: Math.max(10, Theme.fontSmall - 1)
            elide: Text.ElideRight
        }
    }
    Rectangle {
        anchors.fill: parent; anchors.margins: 1
        radius: root.radius - 1
        color: "transparent"
        border.width: 1; border.color: Theme.accent
        visible: root.activeFocus
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
