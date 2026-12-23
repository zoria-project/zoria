// WelcomeParts.qml: the welcome's page for taking a preset apart: its eight parts, a few small things, and a line to try.
import QtQuick
import qs.config
import qs.services
import "welcomeText.js" as Words

Item {
    id: root
    required property var tui
    readonly property var parts: Settings.slots.map(s => s.id)
    readonly property var names: Settings.builtinPresets.map(p => p.name)
    property var waiting: ({})                     // part: the preset asked for, until the keys rest
    property int at: 0                             // the parts, then the small things, then the line
    readonly property var small: [
        { id: "hare", on: Config.desktopHare, flip: () => Settings.setConfig("desktopHare", !Config.desktopHare) },
        { id: "snow", on: Config.snowMode !== "off", flip: () => Settings.setConfig("snowMode", Config.snowMode === "off" ? "on" : "off") },
        { id: "icons", on: Config.desktopIconsOn, flip: () => Settings.setConfig("desktopIconsOn", !Config.desktopIconsOn) },
        { id: "moves", on: Config.wallpaperDetails, flip: () => Settings.setConfig("wallpaperDetails", !Config.wallpaperDetails) },
        { id: "still", on: Config.reducedMotion, flip: () => Settings.setConfig("reducedMotion", !Config.reducedMotion) },
        { id: "large", on: Config.uiScale > 100, flip: () => Settings.setConfig("uiScale", Config.uiScale > 100 ? 100 : 125) }
    ]
    readonly property int line: parts.length + small.length
    readonly property var foot: [["↑ ↓", "choose"], ["← →", "change"], ["Enter", at < parts.length ? "more of it in Settings" : at < line ? "switch" : "ask the launcher", () => root.enter()],
        ["Tab", "next page", () => root.tui.next()], ["Esc", "leave", () => root.tui.leave()]]

    function sourceOf(part) { return waiting[part] || Settings.slotSource(part) }
    function turn(i, d) {
        const part = parts[i], now = names.indexOf(sourceOf(part)), w = Object.assign({}, waiting)
        w[part] = names[(Math.max(now, d > 0 ? -1 : 0) + d + names.length) % names.length]
        waiting = w
        settle.restart()
    }
    Timer {
        id: settle
        interval: 320
        onTriggered: { const w = root.waiting; for (const part in w) Settings.applySlot(part, w[part]); root.waiting = ({}) }
    }
    function enter() {
        if (at < parts.length) { root.tui.leave(); Settings.openDomain("PARTS") }
        else if (at < line) small[at - parts.length].flip()
        else tryIt(field.text)
    }
    function tryIt(words) { if (words.trim() !== "") Ui.launcherFromWelcome(words) }
    function to(n) {
        at = Math.max(0, Math.min(line, n))
        if (at === line) field.forceActiveFocus(); else root.tui.forceActiveFocus()
    }
    function key(ev) {
        const k = ev.key
        if (k === Qt.Key_Down) to(at + 1)
        else if (k === Qt.Key_Up) to(at - 1)
        else if (k === Qt.Key_Return || k === Qt.Key_Enter) enter()
        else if (at === line) return false
        else if (k === Qt.Key_Left || k === Qt.Key_Right) { if (at < parts.length) turn(at, k === Qt.Key_Right ? 1 : -1); else enter() }
        else if (k === Qt.Key_Space && at >= parts.length) enter()
        else return false
        return true
    }

    WelcomeCell { tui: root.tui; col: 28; row: 2; text: Words.PARTS.title; font.bold: true }
    WelcomeCell { tui: root.tui; col: 28; row: 3; text: Words.PARTS.line; color: Theme.fgDim }

    WelcomeFrame { tui: root.tui; col: 28; row: 5; cols: 57; rows: 20; title: "parts" }
    Repeater {
        model: root.parts
        Item {
            id: part
            required property string modelData
            required property int index
            readonly property bool here: root.at === index
            readonly property string from: root.sourceOf(modelData)
            readonly property color ink: here || from !== Config.presetName ? Theme.fg : Theme.fgDim
            x: Math.round(30 * root.tui.cw)
            y: (7 + index * 2) * root.tui.lh
            width: Math.round(53 * root.tui.cw)
            height: root.tui.lh
            Rectangle { width: Math.round(22 * root.tui.cw); height: parent.height; visible: part.here; color: Theme.accent }
            WelcomeCell { tui: root.tui; col: 1; cols: 21; text: (Words.PARTS.names[part.modelData] || [part.modelData])[0]; font.bold: part.here; color: part.here ? Theme.onAccent : Theme.fg }
            MouseArea { anchors.fill: parent; onClicked: root.to(part.index) }
            WelcomeCell { tui: root.tui; col: 24; cols: 2; text: "◂"; color: part.ink; MouseArea { anchors.fill: parent; onClicked: { root.to(part.index); root.turn(part.index, -1) } } }
            WelcomeCell { tui: root.tui; col: 26; cols: 23; text: part.from === "custom" ? "your own" : part.from; color: part.ink; font.bold: part.here }
            WelcomeCell { tui: root.tui; col: 50; cols: 2; text: "▸"; color: part.ink; MouseArea { anchors.fill: parent; onClicked: { root.to(part.index); root.turn(part.index, 1) } } }
        }
    }
    WelcomeFrame { tui: root.tui; col: 86; row: 5; cols: 42; rows: 20; title: "small things" }
    Repeater {
        model: root.small.length                   // the rows stay while what they say changes
        Item {
            id: thing
            required property int index
            readonly property var what: root.small[index]
            readonly property bool here: root.at === root.parts.length + index
            x: Math.round(88 * root.tui.cw)
            y: (7 + index * 2) * root.tui.lh
            width: Math.round(38 * root.tui.cw)
            height: root.tui.lh
            Rectangle { anchors.fill: parent; visible: thing.here; color: Theme.accent }
            WelcomeTick { tui: root.tui; col: 1; on: thing.what.on; hot: thing.here; text: Words.PARTS.small[thing.what.id] }
            MouseArea { anchors.fill: parent; onClicked: { root.to(root.parts.length + thing.index); thing.what.flip() } }
        }
    }
    WelcomeCell {
        tui: root.tui; col: 28; row: 26; cols: 100; color: Theme.fgDim
        text: root.at < root.parts.length ? (Words.PARTS.names[root.parts[root.at]] || ["", ""])[1] : ""
    }
    WelcomeCell { tui: root.tui; col: 28; row: 27; cols: 100; text: Words.PARTS.back; color: Theme.fgDim }

    WelcomeFrame { tui: root.tui; col: 28; row: 29; cols: 100; rows: 7; title: "try it"; hot: root.at === root.line }
    WelcomeCell { tui: root.tui; col: 31; row: 31; text: ">"; font.bold: true }
    TextInput {
        id: field
        x: Math.round(33 * root.tui.cw)
        y: 31 * root.tui.lh
        width: Math.round(92 * root.tui.cw)
        height: root.tui.lh
        clip: true
        verticalAlignment: TextInput.AlignVCenter
        color: Theme.fg
        selectionColor: Theme.accent
        selectedTextColor: Theme.onAccent
        font.family: Theme.terminalFont
        font.pixelSize: root.tui.px
        onActiveFocusChanged: if (activeFocus) root.at = root.line
        WelcomeCell { tui: root.tui; visible: field.text === ""; text: Words.PARTS.tryHint; color: Theme.fgDim }
    }
    Row {
        x: Math.round(33 * root.tui.cw)
        y: 33 * root.tui.lh
        spacing: Math.round(4 * root.tui.cw)
        Repeater {
            model: Words.PARTS.tries
            WelcomeCell { required property string modelData; tui: root.tui; text: modelData; color: Theme.accent; MouseArea { anchors.fill: parent; onClicked: { field.text = parent.modelData; root.to(root.line) } } }
        }
    }
}
