// BarButton.qml — square bar button (Nerd Font glyph and/or text).
import QtQuick
import qs.config

Rectangle {
    id: root
    property string glyph: ""
    property bool dot: false                 // a round dot in the critical red in place of the glyph (ATTACHE's launcher)
    property string text: ""
    property bool active: false
    property int badge: 0
    property bool orb: false
    property bool prominent: false      // tonal: always in the accent's container (the start button)
    signal clicked()

    readonly property bool tonal: Theme.tonal && !orb
    readonly property bool hot: mouse.containsMouse || active
    implicitWidth: orb ? implicitHeight : Math.max(implicitHeight, content.implicitWidth + (tonal ? 20 : 14))
    implicitHeight: orb ? Math.max(24, Math.min(38, Config.barHeight - 4)) : tonal ? 34 : 30
    radius: orb ? width / 2 : tonal ? (prominent ? Math.min(12, height / 2) : height / 2) : 0
    color: tonal ? (prominent ? (mouse.pressed ? Qt.tint(Theme.accentSoft, Theme.pressLayer) : hot ? Qt.alpha(Theme.accent, 0.3) : Theme.accentSoft)
                    : active ? Theme.accentSoft : mouse.pressed ? Theme.pressLayer : mouse.containsMouse ? Theme.hoverLayer : "transparent")
        : hot ? Theme.accent : (orb ? Qt.alpha(Config.aeroGlowTint, 0.3) : "transparent")
    Behavior on color { enabled: root.tonal; ColorAnimation { duration: 120 } }
    border.width: orb ? 1 : 0
    border.color: orb ? Qt.alpha("white", 0.75) : "transparent"

    Rectangle {
        visible: root.orb
        anchors.fill: parent; anchors.margins: 3; radius: width / 2
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha("white", 0.78) }
            GradientStop { position: 0.43; color: Config.aeroGlowTint }
            GradientStop { position: 1; color: Qt.darker(Config.aeroGlowTint, 1.8) }
        }
    }

    Row {
        id: content
        anchors.centerIn: parent
        spacing: 6
        Rectangle {
            visible: root.dot
            width: 12; height: 12; radius: 6
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.critical
            border.width: 1; border.color: Qt.darker(Theme.critical, 1.5)
        }
        Text {
            visible: root.glyph !== "" && !root.dot
            text: root.glyph
            color: root.tonal ? (root.prominent || root.active ? Theme.accent : Theme.barInk) : root.hot ? Theme.onAccent : Theme.barInk
            font.family: Theme.font
            font.pixelSize: 18
            anchors.verticalCenter: parent.verticalCenter
            style: root.orb ? Text.Outline : Text.Normal
            styleColor: root.orb ? Qt.alpha(Theme.bg, 0.65) : "transparent"
        }
        Text {
            visible: root.text !== ""
            text: Theme.say(root.text)
            color: root.tonal ? (root.prominent || root.active ? Theme.accent : Theme.barInk) : root.hot ? Theme.onAccent : Theme.barInk
            font.family: Theme.font
            font.pixelSize: root.tonal ? Theme.fontNormal : Theme.fontSmall
            font.weight: root.tonal ? Font.DemiBold : Font.Bold
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    Rectangle {
        visible: root.badge > 0
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: root.tonal ? 0 : 2
        width: Math.max(height, badgeText.implicitWidth + 6)
        height: root.tonal ? 15 : 12
        radius: root.tonal ? height / 2 : 0
        color: root.tonal ? Theme.accent : root.hot ? Theme.onAccent : Theme.accent
        Text {
            id: badgeText
            anchors.centerIn: parent
            text: root.badge > 99 ? "99" : root.badge
            color: root.tonal ? Theme.onAccent : root.hot ? Theme.accent : Theme.onAccent
            font.family: Theme.font
            font.pixelSize: root.tonal ? 10 : 9
            font.bold: true
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
