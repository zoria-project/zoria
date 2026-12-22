// HareFlight.qml — the rabbit in your hand, and while it falls (DesktopHare.qml): a layer over the whole desktop that only
// shows it and takes no clicks. The rabbit's own small surface stays where it was and keeps the pointer. Before 2026-12-22 that
// surface itself grew to the whole screen, and for a moment its old picture lay in the screen's top left corner.
import QtQuick
import Quickshell
import Quickshell.Wayland

PanelWindow {
    id: flight
    required property HareSprite sprite
    property real handX: 0
    property real handY: 0
    property bool there: false                        // its first picture is on the screen
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    mask: Region {}
    WlrLayershell.layer: WlrLayer.Bottom
    WlrLayershell.namespace: "zoria-desktop"
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
    HareSprite {
        x: flight.handX
        y: flight.handY
        pixel: flight.sprite.pixel
        head: flight.sprite.head
        body: flight.sprite.body
        dye: flight.sprite.dye
        facingLeft: flight.sprite.facingLeft
        sleeping: flight.sprite.sleeping
        held: flight.sprite.held
        still: true
        onPainted: if (width > 0 && flight.width > width * 2) shown.start()
    }
    Timer { id: shown; interval: 34; onTriggered: flight.there = true }
}
