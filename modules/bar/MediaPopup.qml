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

    // Follow the ticker item itself. The old cached X coordinate became stale
    // whenever TaskStrip or another panel module changed width.
    PopupPlacement {
        id: placement
        anchorWindow: root.anchorWindow
        requestedWidth: 420
        requestedHeight: card.implicitHeight
        gap: 8
    }
    anchor.item: anchorItem
    anchor.edges: placement.upwards ? Edges.Top : Edges.Bottom
    anchor.gravity: placement.upwards ? Edges.Top : Edges.Bottom
    anchor.adjustment: PopupAdjustment.All
    anchor.margins.top: placement.upwards ? 0 : placement.anchorMargin
    anchor.margins.bottom: placement.upwards ? placement.anchorMargin : 0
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
