import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import "snow.js" as Snow

PanelWindow {
    id: layer
    required property var modelData
    required property var surfaces
    screen: modelData
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    mask: Region {}
    WlrLayershell.layer: WlrLayer.Bottom
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
    WlrLayershell.namespace: "revish-snow"

    SnowField {
        anchors.fill: parent
        density: Config.snowDensity
        visitor: Config.snowCat
        style: Config.checkerTrim ? "diamond" : Config.surfaceStyle === "glass" || Theme.radius > 3 ? "soft" : "pixel"
        ink: Qt.tint("#f6fbff", Qt.alpha(Theme.accent, 0.13))
        edges: {
            const s = layer.screen
            if (!s) return []
            const wf = Windows.wayfire, hypr = Windows.hypr
            const rects = wf && wf.known ? wf.rects : hypr ? hypr.frontRects : []
            const result = Snow.ledges(rects, s, !!hypr)
            if (!Ui.ghost) {
                for (const p of layer.surfaces)
                    if (p && p.screen === s && p.visible && p.snowEdge) result.push(p.snowEdge)
            }
            return result
        }
    }
}
