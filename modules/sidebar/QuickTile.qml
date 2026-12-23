// QuickTile.qml — one quick toggle as a tile (the tonal CONTROL, STANDARD): the icon in a disc, the name, and under it what
// it is doing now ("Connected", "Off", the network's name). On fills the tile with the accent's container and the disc with
// the accent; off is a quiet grey tile. The words under the name answer "what happens if I press it" before it is pressed.
import QtQuick
import qs.config

Rectangle {
    id: root
    property string glyph: ""
    property string title: ""
    property string shortTitle: ""         // said instead when the title does not fit
    TextMetrics { id: titleFit; font.family: Theme.font; font.pixelSize: Theme.fontSmall; font.weight: Font.DemiBold; text: root.title }
    property string subtitle: ""
    property bool on: false
    property bool compact: false           // one line: the disc beside the words (a short screen)
    signal clicked()
    implicitWidth: 130
    implicitHeight: compact ? Math.max(52, words.implicitHeight + 16)
                            : Math.max(72, disc.y + disc.height + 5 + words.implicitHeight + 8)
    radius: Theme.soft(16)
    color: on ? (mouse.containsMouse ? Qt.tint(Theme.accentSoft, Theme.hoverLayer) : Theme.accentSoft)
        : mouse.pressed ? Theme.alpha(Theme.fg, 0.14) : mouse.containsMouse ? Theme.alpha(Theme.fg, 0.1) : Theme.alpha(Theme.fg, 0.055)
    opacity: enabled ? 1 : 0.45
    Behavior on color { ColorAnimation { duration: 140 } }
    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.name: title
    Accessible.checked: on
    Keys.onPressed: ev => { if (!ev.isAutoRepeat && (ev.key === Qt.Key_Space || ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter)) { root.clicked(); ev.accepted = true } }

    Rectangle {
        id: disc
        x: 10; y: root.compact ? (root.height - height) / 2 : 9
        width: 26; height: 26; radius: 13
        color: root.on ? Theme.accent : Theme.alpha(Theme.fg, 0.1)
        Behavior on color { ColorAnimation { duration: 140 } }
        Text {
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: root.glyph
            color: root.on ? Theme.onAccent : Theme.fg
            font.family: Theme.font
            font.pixelSize: 14
        }
    }
    Column {
        id: words
        clip: true
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: root.compact ? disc.x + disc.width + 8 : 12; anchors.rightMargin: 10
        anchors.top: root.compact ? undefined : disc.bottom
        anchors.topMargin: 5
        anchors.verticalCenter: root.compact ? parent.verticalCenter : undefined
        spacing: 0
        Text {
            width: parent.width
            text: root.shortTitle !== "" && titleFit.advanceWidth > width ? root.shortTitle : root.title
            color: Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
            maximumLineCount: 1
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            text: root.subtitle
            color: root.on ? Theme.accent : Theme.fgDim
            font.family: Theme.font
            font.pixelSize: Math.max(10, Theme.fontSmall - 1)
            textFormat: Text.PlainText
            maximumLineCount: 1
            elide: Text.ElideRight
        }
    }
    Rectangle {
        anchors.fill: parent; anchors.margins: 1
        radius: Math.max(0, root.radius - 1)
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
