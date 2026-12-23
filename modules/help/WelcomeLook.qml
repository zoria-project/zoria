// WelcomeLook.qml: the welcome's presets: the families as pictures, their variants under them.
import QtQuick
import Quickshell
import qs.config
import qs.services
import "welcomeText.js" as Words

Item {
    id: root
    required property var tui
    readonly property var families: Settings.families
    function homeOf(name) { return Math.max(0, families.findIndex(f => f.members.some(m => m.name === name))) }
    property int at: homeOf(Config.presetName)
    property string picked: Config.presetName      // one of the family's
    readonly property var members: families[at] ? families[at].members : []
    readonly property var chosen: members.find(m => m.name === picked) || members[0] || null
    readonly property bool worn: !!chosen && chosen.name === Config.presetName
    readonly property var foot: [["↑ ↓ ← →", "choose"], ["V", "its variants", () => root.variant(1)], ["Enter", "wear it", () => root.wear()],
        ["U", "undo", () => root.undo()], ["Tab", "next page", () => root.tui.next()], ["Esc", "leave", () => root.tui.leave()]]
    readonly property int perRow: 5

    function pictureOf(preset) {
        const v = preset && preset.values || {}
        return v["config.presetScene"] ? Quickshell.shellPath("vendor/scrim/scenes/" + v["config.presetScene"] + "/still.png")
            : v["config.presetWallpaper"] ? Quickshell.shellPath("assets/wallpapers/" + v["config.presetWallpaper"]) : ""
    }
    function move(d) { const n = at + d; if (n < 0 || n >= families.length) return; at = n; picked = members[0].name }
    function variant(d) { if (members.length) picked = members[(members.findIndex(m => m.name === chosen.name) + d + members.length) % members.length].name }
    function wear() { if (chosen && !worn) { Ui.keepWelcome(); Settings.applyPreset(chosen) } }
    function undo() { if (Settings.presetHistory.length) { Ui.keepWelcome(); Settings.revertPreset() } }
    function key(ev) {
        const k = ev.key
        if (k === Qt.Key_Right) move(1)
        else if (k === Qt.Key_Left) move(-1)
        else if (k === Qt.Key_Down) move(perRow)
        else if (k === Qt.Key_Up) move(-perRow)
        else if (k === Qt.Key_V) variant(ev.modifiers & Qt.ShiftModifier ? -1 : 1)
        else if (k === Qt.Key_U) undo()
        else if ((k === Qt.Key_Return || k === Qt.Key_Enter) && !worn) wear()
        else return false
        return true
    }

    WelcomeCell { tui: root.tui; col: 28; row: 2; text: Words.LOOK.title; font.bold: true }
    WelcomeCell { tui: root.tui; col: 28; row: 3; text: Words.LOOK.line; color: Theme.fgDim }
    Repeater {
        model: root.families
        Item {
            id: fam
            required property var modelData
            required property int index
            readonly property bool here: index === root.at
            readonly property var shown: here && root.chosen ? root.chosen : modelData.members[0]
            readonly property int col: 28 + (index % root.perRow) * 20
            readonly property int row: 5 + Math.floor(index / root.perRow) * 10
            WelcomePicture {
                tui: root.tui
                x: Math.round(fam.col * root.tui.cw); y: fam.row * root.tui.lh
                width: Math.round(19 * root.tui.cw); height: 7 * root.tui.lh
                file: root.pictureOf(fam.shown)
                hot: fam.here
                onPicked: if (fam.here) root.variant(1); else root.move(fam.index - root.at)
                onTaken: root.wear()
            }
            WelcomeCell {
                tui: root.tui; col: fam.col; row: fam.row + 7; cols: 19
                text: (fam.here ? "▸ " : "  ") + fam.shown.name + (fam.modelData.members.some(m => m.name === Config.presetName) ? " ●" : "")
                font.bold: fam.here
                color: fam.here ? Theme.fg : Theme.fgDim
            }
        }
    }
    WelcomeFrame { tui: root.tui; col: 28; row: 26; cols: 100; rows: 10; title: root.chosen ? root.chosen.name : ""; note: root.worn ? "worn now" : root.chosen && root.chosen.group ? String(root.chosen.group).toLowerCase() : "" }
    WelcomeCell {
        tui: root.tui; col: 31; row: 28; cols: 94; wrapMode: Text.Wrap; maximumLineCount: 4
        text: { const a = String(root.chosen && root.chosen.about || ""); return a.charAt(0).toUpperCase() + a.slice(1) }
        color: Theme.fgDim
    }
    Row {
        x: Math.round(31 * root.tui.cw)
        y: 33 * root.tui.lh
        spacing: Math.round(2 * root.tui.cw)
        Repeater {
            model: root.members
            Item {
                id: v
                required property var modelData
                readonly property bool here: !!root.chosen && root.chosen.name === modelData.name
                width: vt.width + 2 * root.tui.cw
                height: root.tui.lh
                Rectangle { anchors.fill: parent; color: v.here ? Theme.accent : "transparent" }
                WelcomeCell { id: vt; tui: root.tui; col: 1; text: v.modelData.name; font.bold: v.here; color: v.here ? Theme.onAccent : Theme.fg }
                MouseArea { anchors.fill: parent; onClicked: root.picked = v.modelData.name; onDoubleClicked: root.wear() }
            }
        }
    }
}
