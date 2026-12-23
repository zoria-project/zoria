// WelcomeTick.qml: [x] and what it switches, on the welcome's grid of letters.
import QtQuick
import qs.config

Item {
    id: root
    required property var tui
    property real col: 0
    property real row: 0
    property bool on: false
    property bool hot: false
    property string text: ""
    signal flipped()
    x: Math.round(col * tui.cw)
    y: Math.round(row * tui.lh)
    width: said.width
    height: tui.lh
    WelcomeCell { id: said; tui: root.tui; text: (root.on ? "[x] " : "[ ] ") + root.text; font.bold: root.hot; color: root.hot ? Theme.onAccent : root.on ? Theme.fg : Theme.fgDim }
    MouseArea { anchors.fill: parent; onClicked: root.flipped() }
}
