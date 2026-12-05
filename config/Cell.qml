// Cell.qml — the character grid of the text-mode presets (IBM 3270, MS-DOS; PRESETS 0.9 rule 8).
//
// Every size those presets draw is a whole number of cells. A cell is the advance of the UI font at a whole pixel size:
// 8 x 16 for the DOS VGA font, 9 x 18 for Terminus. Fractional display scales cannot be honoured by a bitmap font, so the
// scale is an integer: the cellScale knob, or by screen height when it is 0.
pragma Singleton
import QtQuick
import Quickshell

Singleton {
    id: root

    readonly property bool on: Config.surfaceStyle === "cell" || Config.cellGrid
    readonly property int screenHeight: Quickshell.screens.length > 0 ? Quickshell.screens[0].height : 720
    // 1 up to 899 px high, 2 up to 1799, 3 above (an 80 x 25 screen drawn in whole cells fits well inside).
    readonly property int scale: Config.cellScale > 0 ? Config.cellScale : Math.max(1, Math.floor(screenHeight / 450))
    readonly property int px: Math.max(8, Theme.fontNormal)           // the font's pixel size at this scale

    TextMetrics {
        id: probe
        font.family: Theme.font
        font.pixelSize: root.px
        text: "MMMMMMMMMM"
    }
    // One cell. The advance is rounded: a proportional fallback font never aligns exactly, a bitmap font always does.
    readonly property int w: Math.max(4, Math.round(probe.advanceWidth / 10))
    readonly property int h: Math.max(8, Math.round(probe.height))

    function cols(pixels) { return Math.floor(pixels / w) }
    function rows(pixels) { return Math.floor(pixels / h) }
    function snapW(pixels) { return Math.max(w, Math.round(pixels / w) * w) }
    function snapH(pixels) { return Math.max(h, Math.round(pixels / h) * h) }
    function downW(pixels) { return Math.max(w, Math.floor(pixels / w) * w) }
    function downH(pixels) { return Math.max(h, Math.floor(pixels / h) * h) }

    // Box-drawing sets (PRESETS 4.3, 5.2). A frame is built from these when it is made of text.
    readonly property var single: ({ tl: "┌", tr: "┐", bl: "└", br: "┘", h: "─", v: "│" })
    readonly property var dbl: ({ tl: "╔", tr: "╗", bl: "╚", br: "╝", h: "═", v: "║" })
    function line(set, columns, left, right, fill) {
        return left + fill.repeat(Math.max(0, columns - 2)) + right
    }
    // A title centred in a top border: ═[ Title ]═
    function titled(set, columns, title) {
        const label = "[ " + title + " ]"
        const room = Math.max(0, columns - 2)
        if (label.length >= room) return set.tl + set.h.repeat(room) + set.tr
        const left = Math.floor((room - label.length) / 2)
        return set.tl + set.h.repeat(left) + label + set.h.repeat(room - left - label.length) + set.tr
    }
}
