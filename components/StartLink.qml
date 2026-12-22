// StartLink.qml — one row of the start menu's places column. White on dark glass by default.
import QtQuick
import qs.config

Rectangle {
    id: root
    property string label: ""
    property bool bold: false
    property color ink: "white"
    property color hoverFill: Qt.alpha("white", 0.22)
    property color hoverBorder: Qt.alpha("white", 0.45)
    property bool dim: false
    signal clicked()
    implicitHeight: 26
    radius: 3
    color: mouse.containsMouse ? root.hoverFill : "transparent"
    border.width: mouse.containsMouse ? 1 : 0
    border.color: root.hoverBorder
    Text {
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left; anchors.right: parent.right; anchors.leftMargin: 8; anchors.rightMargin: 6
        textFormat: Text.PlainText
        text: root.label
        color: root.ink
        font.family: Theme.font
        font.pixelSize: Theme.fontNormal
        font.bold: root.bold
        elide: Text.ElideRight
        style: root.ink === "white" || root.ink === "#ffffff" ? Text.Outline : Text.Normal
        styleColor: "#66000000"
        opacity: root.dim ? 0.6 : 1
    }
    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.clicked() }
}
