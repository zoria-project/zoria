// MediaPopup.qml — media card dropping down from the bar.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components
import qs.modules.sidebar

PopupWindow {
    id: root
    required property var anchorWindow
    required property Item anchorItem
    property bool shown: false

    // Follow the ticker item itself, and clear the full bar height + card shadow so the popup
    // never overlaps a bottom taskbar or top bar even when the ticker is shorter than the bar.
    // Measured, not worked out: from the ticker's edge to the edge of the bar as it is drawn, so the card clears the
    // bar by `breath` whatever the bar's height, frame and shadow (the user, 2026-12-10: it must not touch the panel).
    property int barClearance: 0
    function measure() { barClearance = placement.clearanceOf(anchorItem) }
    onShownChanged: if (shown) measure()
    onAnchorItemChanged: measure()
    PopupPlacement {
        id: placement
        anchorWindow: root.anchorWindow
        requestedWidth: Theme.px(420)
        requestedHeight: card.implicitHeight
        gap: placement.breath + root.barClearance
    }
    anchor.item: anchorItem
    anchor.edges: placement.upwards ? Edges.Top : Edges.Bottom
    anchor.gravity: placement.upwards ? Edges.Top : Edges.Bottom
    anchor.adjustment: PopupAdjustment.All
    anchor.margins.top: placement.upwards ? -placement.anchorMargin : 0
    anchor.margins.bottom: placement.upwards ? 0 : -placement.anchorMargin
    implicitWidth: placement.width
    implicitHeight: placement.height
    color: "transparent"
    visible: shown && Media.hasTrack

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: card.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height
        MediaCard {
            id: card
            width: parent.width
            height: implicitHeight
        }
    }
}
