// MarqueeTxt.qml — one-line text that gently scrolls only when it does not fit.
import QtQuick
import qs.config

Item {
    id: root
    property string text: ""
    property color color: Theme.fg
    property string family: Theme.font
    property int pixelSize: Theme.fontNormal
    property bool bold: false
    property bool running: true
    readonly property bool overflow: label.implicitWidth > width + 2
    implicitHeight: label.implicitHeight
    clip: true

    function resetScroll() {
        scroll.stop()
        label.x = 0
        if (running && overflow) Qt.callLater(() => { if (running && overflow) scroll.restart() })
    }

    Text {
        id: label
        textFormat: Text.PlainText
        text: root.text
        color: root.color
        font.family: root.family
        font.pixelSize: root.pixelSize
        font.bold: root.bold
        width: root.overflow && root.running ? implicitWidth : root.width
        elide: root.overflow && root.running ? Text.ElideNone : Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }

    SequentialAnimation {
        id: scroll
        running: root.running && root.overflow
        loops: Animation.Infinite
        PauseAnimation { duration: 1200 }
        NumberAnimation {
            target: label
            property: "x"
            from: 0
            to: Math.min(0, root.width - label.implicitWidth)
            duration: Math.max(1800, (label.implicitWidth - root.width) * 28)
            easing.type: Easing.InOutSine
        }
        PauseAnimation { duration: 900 }
        NumberAnimation { target: label; property: "x"; to: 0; duration: 450; easing.type: Easing.OutCubic }
    }
    onTextChanged: resetScroll()
    onWidthChanged: resetScroll()
    onRunningChanged: resetScroll()
    onOverflowChanged: resetScroll()
}
