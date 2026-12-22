// ArcanaPlate.qml — one of the tarot drawings (arcana.js) in the preset's ink and brass. `card`: fool, hermit, wheel, death,
// moon, sun; `emblem` and `sunburst` are the small ones (the launcher's button, the wand's end).
import QtQuick
import qs.config
import "arcana.js" as Arcana

Image {
    id: root
    property string card: ""
    property color ground: Theme.surface                // what the shapes are filled with, so they cover what is behind them
    function hex(c) { return "#" + [c.r, c.g, c.b].map(v => ("0" + Math.round(v * 255).toString(16)).slice(-2)).join("") }
    readonly property var inks: ({ ink: hex(Theme.fg), brass: hex(Qt.tint(Theme.surface, Theme.alpha(Theme.amber, 0.62))), card: hex(ground), lamp: hex(Theme.amber) })
    source: card === "emblem" ? Arcana.emblem(inks) : card === "sunburst" ? Arcana.sunburst(inks) : card === "sword" || card === "wand" ? "" : Arcana.plate(card, inks)
    sourceSize.width: Math.round(width * 2)
    sourceSize.height: Math.round(height * 2)
    fillMode: Image.PreserveAspectFit
    smooth: true
    mipmap: true
}
