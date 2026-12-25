// AsciiBar.qml — global meter renderer; its visual language is selected in TUNER.
import QtQuick
import qs.config

Text {
    id: root
    property real value: 0      // 0..1
    property int cells: 12
    property string nerdIcon: "󰓅"
    readonly property real normalizedValue: isFinite(value) ? Math.max(0, Math.min(1, value)) : 0
    readonly property int filled: Math.round(normalizedValue * cells)
    readonly property bool smooth: Config.meterStyle === "smooth"
    // smooth keeps the layout footprint of the text meter (blank cells) and draws a GlossMeter over it
    textFormat: Text.PlainText
    text: smooth ? "\u00a0".repeat(cells) : Config.meterStyle === "nerd"
        ? nerdIcon + " " + "━".repeat(filled) + "╺".repeat(cells - filled)
        : Config.meterStyle === "blocks"
            ? "▐" + "█".repeat(filled) + "░".repeat(cells - filled) + "▌"
            : "[" + "|".repeat(filled) + "·".repeat(cells - filled) + "]"
    color: normalizedValue > 0.9 ? Theme.critical : Config.liveGreen ? Theme.live : Theme.fg
    font.family: Theme.font
    font.pixelSize: Theme.fontSmall

    GlossMeter {
        visible: root.smooth
        anchors.left: parent.left; anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        height: Math.max(10, Theme.fontSmall)
        value: root.normalizedValue
        fill: root.normalizedValue > 0.9 ? Theme.critical : Theme.meterInk
    }
}
