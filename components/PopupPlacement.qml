// Shared placement policy for popups attached to the ZORIA bar.
// It accounts for the opposite-edge dock and for a dock stacked above a bottom bar;
// PopupAdjustment handles the final screen-edge flip/slide/resize in the compositor.
import QtQuick
import qs.config

QtObject {
    required property var anchorWindow
    property int requestedWidth: 380
    property real requestedHeight: 0
    property int gap: 10

    readonly property var screen: anchorWindow ? anchorWindow.screen : null
    // the edge the window it hangs from stands on: the bar's, or a panel of your own's (popupEdge; ROADMAP 7.2)
    readonly property string edge: anchorWindow && anchorWindow.popupEdge ? anchorWindow.popupEdge : Config.barPosition
    readonly property bool upwards: edge === "bottom"
    readonly property bool sideways: edge === "left" || edge === "right"
    readonly property bool hasDock: (Config.desktopLayout === "panel+dock" || Config.desktopLayout === "separate") && Config.dockStyle !== "none" && Config.dockStyle !== "taskstrip" && Config.barStyle !== "deskpanel"
    readonly property int dockExtent: hasDock
        ? Config.dockIconSize + 22 + (Config.dockLabels ? Math.max(16, Theme.fontSmall + 4) : 0) + Config.barMargin
        : 0
    // With a bottom bar the dock is stacked immediately above it, so the popup must
    // cross that reserved zone. With a top bar it is the far-edge height limit.
    readonly property int nearReserved: upwards && !(anchorWindow && anchorWindow.isDock) ? dockExtent : 0
    readonly property int farReserved: upwards ? 0 : dockExtent
    readonly property int sideInset: Math.max(4, Config.barMargin)
    readonly property int width: Math.max(220, Math.min(requestedWidth,
        (screen ? screen.width : requestedWidth) - sideInset * 2))
    readonly property int availableHeight: Math.max(120,
        (screen ? screen.height : 720) - Config.barHeight - Config.barMargin
        - nearReserved - farReserved - gap * 2)
    readonly property int height: Math.max(1, Math.min(Math.ceil(requestedHeight), availableHeight))
    readonly property int anchorMargin: sideways ? 0 : gap + nearReserved
    // from a side bar or panel the gap is to the side (a popup there opens beside it)
    readonly property int sideMargin: sideways ? gap : 0
    // The gap every bar popup keeps to the bar, and how far an item's edge is from the edge of the bar as it is drawn
    // (measured: the bar's height, frame and shadow differ by preset). A popup's gap is breath + that distance, and its
    // margin goes, negative, on the side it opens from: that is the edge the margin moves.
    readonly property int breath: 6
    function clearanceOf(item) {
        const f = anchorWindow && anchorWindow.frameItem ? anchorWindow.frameItem : null
        if (!f || !item) return 0
        const at = item.mapToItem(f, 0, 0)
        return Math.max(0, Math.ceil(edge === "left" ? f.width - at.x - item.width : edge === "right" ? at.x
            : upwards ? at.y : f.height - at.y - item.height))
    }
}
