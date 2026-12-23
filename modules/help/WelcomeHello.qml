// WelcomeHello.qml: the welcome's first page: who this is, and where things are.
import QtQuick
import qs.config
import qs.services
import "welcomeText.js" as Words

Item {
    id: root
    required property var tui
    signal asked(int page)
    readonly property var foot: [["Enter", "begin", () => root.tui.next()], ["↑ ↓", "go to a page"], ["Esc", "leave; >welcome brings it back", () => root.tui.leave()]]
    function key(ev) {
        if (ev.key !== Qt.Key_Down && ev.key !== Qt.Key_Up) return false
        root.asked(ev.key === Qt.Key_Down ? 1 : Words.PAGES.length - 1)
        return true
    }
    // as it is bound now (zoria-helper adapter keysheet), else the default
    function keyFor(label, fallback) {
        const hit = Hotkeys.fixed.find(b => String(b.label).toLowerCase().indexOf(label) === 0)
        return hit ? hit.key : fallback
    }
    readonly property int hour: new Date().getHours()

    WelcomeCell { tui: root.tui; col: 30; row: 4; text: Words.HARE.join("\n"); color: Theme.accent }
    WelcomeCell {
        tui: root.tui; col: 50; row: 5; font.bold: true
        text: Words.HELLO.greeting[root.hour < 5 ? "night" : root.hour < 12 ? "morning" : root.hour < 18 ? "day" : "evening"]
    }
    Repeater {
        model: Words.HELLO.lines
        WelcomeCell { required property string modelData; required property int index; tui: root.tui; col: 50; row: 7 + 2 * index; text: modelData; color: index ? Theme.fgDim : Theme.fg }
    }
    WelcomeCell { tui: root.tui; col: 50; row: 11; text: Words.HELLO.how.join("\n"); color: Theme.fgDim }

    WelcomeFrame { tui: root.tui; col: 28; row: 17; cols: 100; rows: 17; title: Words.HELLO.keysTitle }
    Repeater {
        model: Words.KEYS
        Item {
            id: line
            required property var modelData
            required property int index
            WelcomeCell { tui: root.tui; col: 31; row: 19 + line.index * 2; cols: 14; text: root.keyFor(line.modelData[0], line.modelData[1]); font.bold: true }
            WelcomeCell { tui: root.tui; col: 46; row: 19 + line.index * 2; cols: 13; text: line.modelData[2] }
            WelcomeCell { tui: root.tui; col: 60; row: 19 + line.index * 2; cols: 66; text: line.modelData[3]; color: Theme.fgDim }
        }
    }
}
