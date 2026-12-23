// WelcomeWords.qml: a page of the welcome that is only words: how it works, and why it is like this (welcomeText.js).
import QtQuick
import qs.config
import "welcomeText.js" as Words

Item {
    id: root
    required property var tui
    property var text: ({ title: "", line: "", points: [] })
    property bool hare: false
    property int at: 0
    readonly property int pace: Math.max(4, Math.min(6, Math.floor(32 / Math.max(1, text.points.length))))
    readonly property var foot: [["↑ ↓", "read"], ["Tab", "next page", () => root.tui.next()], ["Esc", "leave", () => root.tui.leave()]]
    function key(ev) {
        if (ev.key === Qt.Key_Down) at = Math.min(text.points.length - 1, at + 1)
        else if (ev.key === Qt.Key_Up) at = Math.max(0, at - 1)
        else return false
        return true
    }
    WelcomeCell { tui: root.tui; col: 28; row: 2; text: root.text.title; font.bold: true }
    WelcomeCell { tui: root.tui; col: 28; row: 3; text: root.text.line; color: Theme.fgDim }
    WelcomeCell { tui: root.tui; visible: root.hare; col: 108; row: 24; text: Words.HARE.join("\n"); color: Theme.lineDim }
    Repeater {
        model: root.text.points
        Item {
            id: point
            required property var modelData
            required property int index
            readonly property bool here: index === root.at
            readonly property int lines: modelData[2] !== "" ? 3 : 2
            x: Math.round(28 * root.tui.cw)
            y: (5 + index * root.pace) * root.tui.lh
            width: Math.round(98 * root.tui.cw)
            height: lines * root.tui.lh
            Rectangle { width: Math.max(3, Math.round(root.tui.cw / 2)); height: parent.height; color: point.here ? Theme.accent : Theme.lineDim }
            WelcomeCell { tui: root.tui; col: 3; text: point.modelData[0]; font.bold: true; color: point.here ? Theme.accent : Theme.fg }
            WelcomeCell { tui: root.tui; col: 3; row: 1; text: point.modelData[1] + (point.modelData[2] !== "" ? "\n" + point.modelData[2] : ""); color: point.here ? Theme.fg : Theme.fgDim }
            MouseArea { anchors.fill: parent; onClicked: root.at = point.index }
        }
    }
}
