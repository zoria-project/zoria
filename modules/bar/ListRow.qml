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
    property bool marks: true            // room for the "> " of the current row; false in a list of actions, where none is
    signal clicked()

    width: parent ? parent.width : 300
    height: detail !== "" ? 36 : 26
    radius: Math.min(Theme.hl, 8)
    color: mouse.containsMouse ? Theme.accent : (current ? Theme.bgRaised : "transparent")

    readonly property string sign: Theme.plain ? Theme.g(0xF012C) + " " : "> "        // a tick, or the prompt of the terminal looks
    readonly property bool marker: marks && glyph === ""
    function esc(t) { return t.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;") }
    TextMetrics { id: mark; text: root.sign; font.family: Theme.font; font.pixelSize: Theme.fontSmall; font.bold: true }
    Text {
        visible: root.marker && root.current
        x: 6
        y: names.y
        textFormat: Text.PlainText
        text: root.sign
        color: mouse.containsMouse ? Theme.onAccent : Theme.fg
        font: mark.font
    }
    Column {
        id: names
        anchors.left: parent.left
        anchors.leftMargin: root.glyph !== "" ? 32 : root.marker ? 6 + Math.ceil(mark.advanceWidth) : 6
        anchors.right: rightText.left
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        Text {
            width: parent.width
            textFormat: root.aside !== "" ? Text.StyledText : Text.PlainText
            text: root.aside !== "" ? esc(root.text) + "<font color='" + (mouse.containsMouse ? Theme.onAccent : Theme.fgDim) + "'>&nbsp;&nbsp;&nbsp;" + esc(root.aside) + "</font>" + (root.busy ? "&nbsp;&nbsp;…" : "")
                : root.text + (root.busy ? "  …" : "")
            elide: Text.ElideRight
            color: mouse.containsMouse ? Theme.onAccent : Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            font.bold: root.current
        }
        Text {
            visible: root.detail !== ""
            width: parent.width
            textFormat: Text.PlainText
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
        textFormat: Text.PlainText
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
        textFormat: Text.PlainText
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
