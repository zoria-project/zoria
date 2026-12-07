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
    readonly property int barClearance: Math.max(0, Math.ceil((Config.barHeight - (anchorItem && anchorItem.height > 0 ? anchorItem.height : 30)) / 2))
        + Theme.shadow + (anchorWindow && anchorWindow.orbOverhang ? anchorWindow.orbOverhang : 0)
    PopupPlacement {
        id: placement
        anchorWindow: root.anchorWindow
        requestedWidth: Theme.px(420)
        requestedHeight: card.implicitHeight
        gap: 14 + root.barClearance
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
