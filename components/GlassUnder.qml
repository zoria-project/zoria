// GlassUnder.qml — on Wayfire, a bare surface exactly under one glass shape of a larger window.
// Wayfire 0.11 blurs a whole surface, picked by its namespace (no blur protocol), so a full-screen window
// such as the launcher cannot be blurred where its glass is and nowhere else. This surface sits on the
// layer below at the glass's place; Wayfire blurs what lies behind it ("revish-glass" is in the rule,
// tools/helper/adapters/wayfire.cpp) and the window above shows that through its translucent glass.
// Wayfire shows the blur in proportion to the surface's own alpha (none at 0, whole from about half), so
// this surface carries the glass's tint at that strength and the glass above leaves its own tint out
// (`active`). Elsewhere it is never shown: the other compositors take the window's own blur region.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services

PanelWindow {
    id: under
    property bool wanted: false
    property rect area: Qt.rect(0, 0, 0, 0)       // in the screen's coordinates
    property real radius: 8
    property color tint: Config.glassTint
    readonly property bool active: visible

    visible: wanted && Compositor.wayfire && area.width > 1 && area.height > 1
    anchors { top: true; left: true }
    margins { top: Math.round(area.y); left: Math.round(area.x) }
    implicitWidth: Math.round(area.width)
    implicitHeight: Math.round(area.height)
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    Rectangle {                                    // rounded: the corners stay unblurred
        anchors.fill: parent
        radius: under.radius
        color: Qt.alpha(under.tint, Math.max(0.55, Config.glassTintAlpha))
    }
    mask: Region {}
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.namespace: "revish-glass"
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
}
