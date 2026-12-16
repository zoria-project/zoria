// Allocate from the actual space left by the tray and media. Never measure
// the rendered labels to choose a mode: hiding them must not change the budget.
import QtQuick

Flickable {
    id: root
    required property int taskCount
    required property int iconSize
    required property int labelSize
    required property bool wantLabels
    readonly property int gap: 3
    clip: true
    function tileWidth(preferred) {
        return adaptive ? Math.max(minimumTile, Math.min(preferred, slotWidth)) : preferred
    }
    property bool adaptive: false
    property bool keepNames: false
    readonly property int slotWidth: Math.max(0, Math.floor((width + gap) / Math.max(1, taskCount)) - gap)
    readonly property bool labels: wantLabels && (keepNames || !adaptive || slotWidth >= iconSize + 18 + 3 * labelSize)
    readonly property int minimumTile: keepNames && wantLabels ? iconSize + 18 + 3 * labelSize : Math.max(24, Math.min(32, iconSize + 4))
    // Keep a usable hit area as icons shrink. The slot budget never depends
    // on the rendered icon, so adding a module cannot cause size oscillation.
    readonly property int fittedIconSize: !adaptive || labels ? iconSize
        : Math.min(iconSize, Math.max(minimumTile, slotWidth) - 8)
    contentHeight: height
    flickableDirection: Flickable.HorizontalFlick
    boundsBehavior: Flickable.StopAtBounds
    interactive: (adaptive || keepNames) && contentWidth > width
    onContentWidthChanged: clampScroll()
    onWidthChanged: clampScroll()
    function clampScroll() {
        contentX = Math.max(0, Math.min(contentX, contentWidth - width))
    }
    WheelHandler {
        enabled: root.interactive
        onWheel: event => {
            const delta = event.pixelDelta.y || event.angleDelta.y / 120 * (root.minimumTile + root.gap)
            if (!delta) { event.accepted = false; return }
            root.contentX -= delta
            root.clampScroll()
            event.accepted = true
        }
    }
}
