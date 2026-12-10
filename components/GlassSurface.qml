// GlassSurface.qml — the six-layer glass recipe (PRESETS 6.3), bottom to top:
//   1 compositor blur (the window requests it with `BackgroundEffect.blurRegion: glass.blurRegion`)
//   2 tint at glassTintAlpha   3 vertical gradient   4 diagonal highlight band
//   5 1px light inner border   6 1px dark outer border
// Layer 1 lives on the window, not here: a layer-shell surface asks for blur as a whole.
import QtQuick
import Quickshell
import qs.config

Item {
    id: root
    property color tint: Config.glassTint
    property real tintAlpha: Config.glassTintAlpha
    property real gloss: Config.aeroGloss
    property bool band: Config.glassHighlightBand
    property real radius: 8
    property color outerBorder: "#8c1f3a5c"
    property color innerBorder: "#80ffffff"
    default property alias content: slot.data

    // Region to hand to the owning window; coordinates are relative to that window. mapToItem is not
    // reactive, so the origin is re-read when this item is laid out; call resync() after moving an ancestor.
    property point origin: Qt.point(0, 0)
    function resync() { origin = mapToItem(null, 0, 0) }
    Component.onCompleted: Qt.callLater(resync)
    onWidthChanged: Qt.callLater(resync)
    onHeightChanged: Qt.callLater(resync)
    onVisibleChanged: Qt.callLater(resync)
    readonly property Region blurRegion: Region {
        x: root.origin.x
        y: root.origin.y
        // blur.fallback = none: an empty region, so the compositor is asked for nothing
        width: Config.blurFallback === "none" ? 0 : root.width
        height: Config.blurFallback === "none" ? 0 : root.height
        radius: root.radius
    }

    Rectangle {                                   // 6 dark outer border, 2 tint
        anchors.fill: parent
        radius: root.radius
        color: Qt.alpha(root.tint, root.tintAlpha)
        border.width: 1
        border.color: root.outerBorder
    }
    Rectangle {                                   // 3 vertical gradient, lighter at the top
        anchors.fill: parent; anchors.margins: 1
        radius: Math.max(0, root.radius - 1)
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha("white", 0.20 * (0.4 + root.gloss)) }
            GradientStop { position: 0.5; color: Qt.alpha("white", 0.04) }
            GradientStop { position: 1; color: Qt.alpha("black", 0.10) }
        }
    }
    Item {                                        // 4 diagonal highlight band, clipped to the surface
        anchors.fill: parent; anchors.margins: 1
        visible: root.band && root.gloss > 0
        clip: true
        Rectangle {
            width: parent.width * 0.9; height: parent.height * 3
            x: -parent.width * 0.15; y: -parent.height * 0.5
            rotation: 28
            transformOrigin: Item.Center
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 0.5; color: Qt.alpha("white", 0.10 + root.gloss * 0.25) }
                GradientStop { position: 1; color: "transparent" }
            }
        }
    }
    Item {                                        // 4b two thin reflections beside the band, as light catches a pane's edge
        anchors.fill: parent; anchors.margins: 1
        visible: root.band && root.gloss > 0
        clip: true
        Repeater {
            model: [{ at: 0.62, w: 0.05, a: 0.5 }, { at: 0.70, w: 0.02, a: 0.35 }]
            Rectangle {
                required property var modelData
                width: Math.max(3, parent.width * modelData.w); height: parent.height * 3
                x: parent.width * modelData.at; y: -parent.height
                rotation: 28
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "transparent" }
                    GradientStop { position: 0.5; color: Qt.alpha("white", (0.06 + root.gloss * 0.14) * modelData.a) }
                    GradientStop { position: 1; color: "transparent" }
                }
            }
        }
    }
    Rectangle {                                   // 5 light inner border
        anchors.fill: parent; anchors.margins: 1
        radius: Math.max(0, root.radius - 1)
        color: "transparent"
        border.width: 1
        border.color: root.innerBorder
    }
    Item { id: slot; anchors.fill: parent; anchors.margins: 2 }
}
