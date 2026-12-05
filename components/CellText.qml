// CellText.qml — a run of text that occupies a whole number of character cells, optionally in reverse video.
// The width is the column count times the cell width, so neighbours line up on the grid whatever the font does.
import QtQuick
import qs.config

Item {
    id: root
    property string text: ""
    property color color: Theme.fg
    property color background: "transparent"
    property bool reverse: false              // swap ink and ground (the 3270 / DOS selection)
    property color reverseGround: Theme.accent
    property color reverseInk: Theme.onAccent
    property bool underline: false
    property int textFormat: Text.PlainText   // StyledText lets one letter carry another colour (hotkeys)
    readonly property int columns: textFormat === Text.PlainText ? text.length : text.replace(/<[^>]*>/g, "").length
    width: columns * Cell.w
    height: Cell.h

    Rectangle {
        anchors.fill: parent
        color: root.reverse ? root.reverseGround : root.background
        visible: root.reverse || root.background.a > 0
    }
    Text {
        x: 0; y: 0
        width: parent.width; height: parent.height
        text: root.text
        textFormat: root.textFormat
        color: root.reverse ? root.reverseInk : root.color
        font.family: Theme.font
        font.pixelSize: Cell.px
        font.hintingPreference: Font.PreferFullHinting
        verticalAlignment: Text.AlignVCenter
        renderType: Text.NativeRendering
        wrapMode: Text.NoWrap
    }
    Rectangle {
        visible: root.underline
        x: 0; y: parent.height - 2; width: parent.width; height: 1
        color: root.reverse ? root.reverseInk : root.color
    }
}
