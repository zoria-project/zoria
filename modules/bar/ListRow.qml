// ListRow.qml — selectable popup row: marker, text, dim detail, optional right label.
import QtQuick
import Quickshell
import qs.config

Rectangle {
    id: root
    property string text: ""
    property string detail: ""
    property string trailing: ""
    property string glyph: ""            // a picture before the name (then no "> " marker: the row's ground says which is current)
    property string aside: ""            // a few dim words after the name, on its line
    property bool current: false
    property bool busy: false
    signal clicked()

    width: parent ? parent.width : 300
    height: detail !== "" ? 36 : 26
    color: mouse.containsMouse ? Theme.accent : (current ? Theme.bgRaised : "transparent")

    Column {
        anchors.left: parent.left
        anchors.leftMargin: root.glyph !== "" ? 32 : 6
        anchors.right: rightText.left
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        Text {
            width: parent.width
            textFormat: root.aside !== "" ? Text.StyledText : Text.PlainText
            text: root.aside !== "" ? root.text + "<font color='" + (mouse.containsMouse ? Theme.onAccent : Theme.fgDim) + "'>&nbsp;&nbsp;&nbsp;" + root.aside + "</font>"
                : (root.glyph !== "" ? "" : root.current ? "> " : "  ") + root.text + (root.busy ? "  …" : "")
            elide: Text.ElideRight
            color: mouse.containsMouse ? Theme.onAccent : Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            font.bold: root.current
        }
        Text {
            visible: root.detail !== ""
            width: parent.width
            leftPadding: 16
            text: root.detail
            elide: Text.ElideRight
            color: mouse.containsMouse ? Theme.onAccent : Theme.fgDim
            font.family: Theme.font
            font.pixelSize: 10
        }
    }

    Text {
        visible: root.glyph !== ""
        x: 8
        width: 18
        horizontalAlignment: Text.AlignHCenter
        anchors.verticalCenter: parent.verticalCenter
        text: root.glyph
        color: mouse.containsMouse ? Theme.onAccent : root.current ? Theme.accent : Theme.fgDim
        font.family: Theme.font
        font.pixelSize: Theme.fontNormal + 2
    }

    Text {
        id: rightText
        anchors.right: parent.right
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        text: root.trailing
        color: mouse.containsMouse ? Theme.onAccent : Theme.fgDim
        font.family: Theme.font
        font.pixelSize: 10
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
