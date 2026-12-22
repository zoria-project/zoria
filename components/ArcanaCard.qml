// ArcanaCard.qml — a whole tarot card: the number, the drawing, the name, inside the turned-in frame. The chosen one is
// raised and lit in the accent; `alarm` (what asks for a second press) turns it to the critical colour.
import QtQuick
import qs.config
import "arcana.js" as Arcana

Rectangle {
    id: root
    property string card: "moon"
    property bool chosen: false
    property bool alarm: false
    implicitWidth: 164
    implicitHeight: 288
    radius: 7
    color: Qt.tint(Theme.surface, alarm ? Theme.alpha(Theme.critical, 0.16) : chosen ? Theme.alpha(Theme.accent, 0.1) : "transparent")
    border.width: 1
    border.color: alarm ? Theme.critical : chosen ? Theme.accent : Theme.line
    ShadowRings { z: -2; dy: root.chosen ? 10 : Theme.shadowDy; radius: root.radius; blur: root.chosen ? 26 : 14; color: Theme.shadowColor }
    ArcanaFrame { inset: 6; notch: 11; line: root.chosen || root.alarm ? Theme.alpha(Theme.amber, 0.6) : Theme.alpha(Theme.amber, 0.3) }
    Text {
        y: 13
        anchors.horizontalCenter: parent.horizontalCenter
        textFormat: Text.PlainText
        text: Arcana.NUMBERS[root.card] || ""
        color: Theme.alpha(Theme.amber, root.chosen ? 1 : 0.7)
        font.family: Theme.fontDisplay
        font.pixelSize: 15
    }
    ArcanaPlate {
        card: root.card
        ground: root.color
        y: 38
        anchors.horizontalCenter: parent.horizontalCenter
        height: root.height - 84
        width: Math.round(height / 1.5)
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 17
        textFormat: Text.PlainText
        text: (Arcana.NAMES[root.card] || "").toUpperCase()
        color: Theme.alpha(Theme.amber, root.chosen ? 1 : 0.7)
        font.family: Theme.fontDisplay
        font.pixelSize: 11
        font.letterSpacing: 2
    }
}
