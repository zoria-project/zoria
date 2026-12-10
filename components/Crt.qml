// Crt.qml — scanlines + animated film grain laid over a panel.
// Purely visual: no input handling, sits on top (give it a high z).
// `holes` (item coordinates) stay untouched — used where real windows show through
// the panel (admin shells).
import QtQuick
import Quickshell
import qs.config
import qs.services
import "holes.js" as Holes

Item {
    id: root
    property var holes: []
    property bool running: visible
    property real scanlines: Config.scanlineOpacity
    property real grain: Config.grainOpacity
    // A panel that hides the effect in some state sets `wanted`, never `visible`: a binding on `visible` would replace the
    // one below and show the grain with "CRT scanlines + grain" switched off.
    property bool wanted: true
    visible: wanted && Config.crtEffects && !Debug.off("crt")
    clip: true

    property int frame: 0
    property real gx: 0
    property real gy: 0
    Timer {
        interval: 83   // ~12 fps, like film
        repeat: true
        running: root.running && root.visible
        onTriggered: {
            root.frame = (root.frame + 1) % 4
            root.gx = -Math.floor(Math.random() * 160)
            root.gy = -Math.floor(Math.random() * 160)
        }
    }

    readonly property var pieces: Holes.pieces(width, height, holes)

    Repeater {
        model: root.pieces
        Item {
            required property var modelData
            x: modelData.x
            y: modelData.y
            width: Math.max(0, modelData.width)
            height: Math.max(0, modelData.height)
            clip: true

            Image {
                x: -parent.x
                y: -parent.y
                width: root.width
                height: root.height
                source: "file://" + Quickshell.shellPath("assets/scanline.png")
                fillMode: Image.Tile
                smooth: false
                opacity: root.scanlines
            }
            Image {
                x: -parent.x + root.gx
                y: -parent.y + root.gy
                width: root.width + 160
                height: root.height + 160
                source: "file://" + Quickshell.shellPath("assets/grain" + root.frame + ".png")
                fillMode: Image.Tile
                smooth: false
                cache: true
                opacity: root.grain
            }
        }
    }
}
