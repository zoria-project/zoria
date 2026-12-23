// WelcomeFrame.qml: a drawn box on the welcome's grid of letters, its title standing in the upper line.
import QtQuick
import qs.config

Item {
    id: root
    required property var tui
    property real col: 0
    property real row: 0
    property int cols: 10
    property int rows: 4
    property string title: ""
    property string note: ""
    property bool hot: false
    property color ink: hot ? Theme.accent : Theme.alpha(Theme.fgDim, 0.5)
    x: Math.round(col * tui.cw)
    y: Math.round(row * tui.lh)
    width: Math.round(cols * tui.cw)
    height: Math.round(rows * tui.lh)

    Rectangle {
        x: Math.round(root.tui.cw / 2)
        y: Math.round(root.tui.lh / 2)
        width: root.width - 2 * x
        height: root.height - 2 * y
        color: "transparent"
        radius: Theme.radius > 0 ? Math.min(8, Theme.radius) : 0
        border.width: root.hot ? 2 : 1
        border.color: root.ink
    }
    Rectangle { visible: root.title !== ""; x: Math.round(2 * root.tui.cw); width: name.width + 2 * root.tui.cw; height: root.tui.lh; color: root.tui.paper }
    WelcomeCell { id: name; tui: root.tui; col: 3; visible: root.title !== ""; text: root.title; font.bold: true }
    Rectangle { visible: root.note !== ""; x: tag.x - root.tui.cw; width: tag.width + 2 * root.tui.cw; height: root.tui.lh; color: root.tui.paper }
    WelcomeCell { id: tag; tui: root.tui; visible: root.note !== ""; x: root.width - width - 3 * root.tui.cw; text: root.note; color: Theme.fgDim }
}
