// WelcomeWall.qml: the welcome's wallpapers: the living ones first, then the picture of every preset.
import QtQuick
import Quickshell
import qs.config
import qs.services
import "welcomeText.js" as Words

Item {
    id: root
    required property var tui
    property bool livingOnly: false
    readonly property var all: {
        const living = [], still = [], had = {}
        for (const p of Settings.builtinPresets.filter(q => !q.variantOf).concat(Settings.builtinPresets.filter(q => q.variantOf))) {
            const s = p.values["config.presetScene"], w = p.values["config.presetWallpaper"]
            if (s) living.push({ name: Words.SCENES[s] || s, of: p.name, folder: Quickshell.shellPath("vendor/scrim/scenes/" + s), file: Quickshell.shellPath("vendor/scrim/scenes/" + s + "/still.png") })
            if (w && !had[w]) { had[w] = true; still.push({ name: Words.place(w), of: p.name, folder: "", file: Quickshell.shellPath("assets/wallpapers/" + w) }) }
        }
        return living.concat(still)
    }
    readonly property var list: livingOnly ? all.filter(p => p.folder !== "") : all
    property int at: Math.max(0, all.findIndex(p => p.file === Wallpaper.shown))
    readonly property int first: Math.max(0, Math.min(Math.floor(at / 3), Math.ceil(list.length / 3) - 2))
    readonly property var foot: [["↑ ↓ ← →", "choose"], ["Enter", "take it", () => root.take()], ["P", "the preset's own", () => Wallpaper.usePresetPicture(true)],
        ["L", livingOnly ? "all" : "living only", () => root.only()]]
        .concat(Scenes.built ? [["S", "more, in SCRIM", () => root.more()]] : []).concat([["Tab", "next page", () => root.tui.next()], ["Esc", "leave", () => root.tui.leave()]])

    function only() { livingOnly = !livingOnly; at = 0 }
    function more() { root.tui.leave(); Panels.setOpen("scrim", true) }
    function take() {
        const p = list[at]
        if (!p || p.file === Wallpaper.shown) return
        if (p.file === Wallpaper.presetPicture) Wallpaper.usePresetPicture(true)
        else if (p.folder !== "") Wallpaper.setScene(p.folder)
        else Wallpaper.set(p.file)
    }
    function flip(key) { Settings.setConfig(key, !Config[key]) }
    function key(ev) {
        const k = ev.key, to = k === Qt.Key_Right ? at + 1 : k === Qt.Key_Left ? at - 1 : k === Qt.Key_Down ? at + 3 : k === Qt.Key_Up ? at - 3 : -2
        if (to !== -2) at = to < 0 ? at : Math.min(to, list.length - 1)
        else if (k === Qt.Key_L) only()
        else if (k === Qt.Key_P) Wallpaper.usePresetPicture(true)
        else if (k === Qt.Key_S && Scenes.built) more()
        else if (k === Qt.Key_C) flip("wallpaperTheme")
        else if (k === Qt.Key_M) flip("wallpaperDetails")
        else if ((k === Qt.Key_Return || k === Qt.Key_Enter) && list[at] && list[at].file !== Wallpaper.shown) take()
        else return false
        return true
    }

    WelcomeCell { tui: root.tui; col: 28; row: 2; text: Words.WALL.title; font.bold: true }
    WelcomeCell { tui: root.tui; col: 28; row: 3; text: Words.WALL.line; color: Theme.fgDim }
    WelcomeCell { tui: root.tui; col: 116; row: 3; cols: 12; horizontalAlignment: Text.AlignRight; text: (root.at + 1) + " of " + root.list.length; color: Theme.fgDim }
    Repeater {
        model: 6
        Item {
            id: pic
            required property int index
            readonly property int i: root.first * 3 + index
            readonly property var p: root.list[i] || null
            readonly property bool here: i === root.at
            readonly property int col: 28 + (index % 3) * 34
            readonly property int row: 5 + Math.floor(index / 3) * 13
            visible: p !== null
            WelcomePicture {
                tui: root.tui
                x: Math.round(pic.col * root.tui.cw); y: pic.row * root.tui.lh
                width: Math.round(32 * root.tui.cw); height: 11 * root.tui.lh
                file: pic.p ? pic.p.file : ""
                hot: pic.here
                onPicked: root.at = pic.i
                onTaken: root.take()
            }
            WelcomeCell {
                tui: root.tui; col: pic.col; row: pic.row + 11; cols: 21; font.bold: pic.here; color: pic.here ? Theme.fg : Theme.fgDim
                text: pic.p ? (pic.here ? "▸ " : "  ") + pic.p.name + (pic.p.file === Wallpaper.shown ? " ●" : "") : ""
            }
            WelcomeCell {
                tui: root.tui; col: pic.col + 17; row: pic.row + 11; cols: 14; horizontalAlignment: Text.AlignRight; color: Theme.fgDim
                text: pic.p ? pic.p.of + (pic.p.folder !== "" ? " ▶" : "") : ""
            }
        }
    }
    WelcomeCell { tui: root.tui; col: 28; row: 32; text: "▶ " + Words.WALL.living; color: Theme.fgDim }
    WelcomeTick { tui: root.tui; col: 28; row: 34; on: Config.wallpaperDetails; text: Words.WALL.moves + "  (M)"; onFlipped: root.flip("wallpaperDetails") }
    WelcomeTick { tui: root.tui; col: 68; row: 34; on: Config.wallpaperTheme; text: Words.WALL.colours + "  (C)"; onFlipped: root.flip("wallpaperTheme") }
}
