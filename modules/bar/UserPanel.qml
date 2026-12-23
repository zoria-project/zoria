// UserPanel.qml — a panel of your own on any edge of a screen (ROADMAP Open work 7.2), one entry of Config.userPanels:
//   edge     top | bottom | left | right (left and right stand the blocks in a column)
//   float    off the edge by a margin, rounded, only as long as its blocks; otherwise the whole edge
//   align    start | center | end, where a floating panel sits along its edge
//   hide     never | autohide (a thin strip until the pointer comes)
//   reserve  windows keep out of its way
//   len      how much of its edge it takes, in percent (0 or none: as long as its blocks); its spacers share the room
//   size     how thick it is (none: as the bar)
//   blocks   launcher, workspaces, clock, cpu, mem, vol, net, bat, media, apps (the pinned applications),
//            panel:<key> (a button for one of the shell's panels), control, session, spacer, separator
// Made, moved and filled in the desktop's edit mode (modules/desktop/DesktopEditor.qml).
// The clock, volume, network and battery blocks open the bar's own popups (calendar, audio, network, battery), hung from
// this panel and opening away from its edge (Ui.togglePopup with the panel's id as `from`).
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    required property var modelData            // "id@screen": one panel on one screen
    readonly property string panelId: String(modelData).split("@")[0]
    readonly property var targetScreen: Quickshell.screens.find(s => s.name === String(modelData).split("@").slice(1).join("@")) || null
    readonly property var p: DeskWidgets.panel(panelId)
    readonly property string edge: p && ["top", "bottom", "left", "right"].indexOf(p.edge) >= 0 ? p.edge : "left"
    readonly property bool vertical: edge === "left" || edge === "right"
    readonly property bool floating: !!(p && p.float)
    readonly property string align: p && ["start", "center", "end"].indexOf(p.align) >= 0 ? p.align : "center"
    readonly property bool autohide: !!p && p.hide === "autohide"
    readonly property var blocks: p && Array.isArray(p.blocks) ? p.blocks : []
    readonly property int thick: Math.max(32, p && p.size > 0 ? Math.round(p.size * Config.uiScaleFactor) : Config.barHeight)
    readonly property color ink: Theme.barInk
    readonly property int whole: targetScreen ? (vertical ? targetScreen.height : targetScreen.width) - 2 * gap : 0
    readonly property int want: floating && p && p.len > 0 ? Math.round(whole * Math.min(100, p.len) / 100) : 0
    readonly property real spare: {
        if (want <= 0) return 0
        let held = 16 - list.spacing, n = 0
        for (let i = 0; i < blockRepeater.count; i++) {
            const l = blockRepeater.itemAt(i)
            if (!l) continue
            held += list.spacing
            if (l.kind === "spacer") n++
            else held += vertical ? l.height : l.width
        }
        return n > 0 ? Math.max(0, Math.floor((want - held) / n)) : 0
    }
    readonly property int gap: floating ? 8 : 0
    readonly property bool open: !autohide || hover.hovered || DeskWidgets.editing
    readonly property int cell: thick - 8
    readonly property string popupEdge: edge             // its popups open away from its edge (components/PopupPlacement.qml)
    property var cells: ({})                             // the blocks the popups hang from (the last of each kind, set by the block)
    function onScreen(item) { const at = item.mapToItem(null, 0, 0); return { x: root.area.x + at.x, y: root.area.y + at.y, w: item.width, h: item.height } }
    function pop(name) { Ui.togglePopup(name, root.targetScreen, root.panelId) }
    function opened(name) { return Ui.popup === name && Ui.popupFrom === root.panelId && Ui.targetScreen === root.targetScreen }
    // ---- Edit Desktop (modules/desktop/EditGrab.qml): where its blocks are, and a picture of one
    function blockRects() {
        const out = []
        for (let i = 0; i < blockRepeater.count; i++) {
            const l = blockRepeater.itemAt(i)
            if (l && l.item && l.width > 0) out.push(Object.assign({ name: l.kind, index: i }, onScreen(l)))
        }
        return out
    }
    function place() { return { x: area.x, y: area.y, w: area.width, h: area.height } }
    function picture(name, done, index) { const l = name === "" ? box : blockRepeater.itemAt(index); return !!l && l.grabToImage(done) }
    readonly property string heldAs: String(modelData)
    // for tests (shell.qml desk panelBlock): where the first block of a kind is on the screen
    function blockRect(kind) {
        for (let i = 0; i < blockRepeater.count; i++) {
            const l = blockRepeater.itemAt(i)
            if (l && l.kind === kind && l.item) return root.onScreen(l.item)
        }
        return null
    }
    // for tests (shell.qml desk panelClick): a click on the first block of a kind
    function clickBlock(kind) {
        for (let i = 0; i < blockRepeater.count; i++) {
            const l = blockRepeater.itemAt(i)
            if (l && l.kind === kind && l.item && l.item.clicked) { l.item.clicked(); return true }
        }
        return false
    }

    screen: targetScreen
    visible: !!p && !!targetScreen
    color: "transparent"
    WlrLayershell.layer: WlrLayer.Top
    // the keyboard while one of its popups is open, as in Bar.qml: Esc and a Wi-Fi password reach a popup through its window
    WlrLayershell.keyboardFocus: Ui.popup !== "" && Ui.popupFrom === root.panelId && Ui.targetScreen === root.targetScreen ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    WlrLayershell.namespace: "zoria-userpanel"
    // it keeps out of the bar's way always, and keeps windows out of its own only when asked to
    exclusionMode: ExclusionMode.Normal
    exclusiveZone: p && p.reserve && !autohide ? thick + gap : 0

    anchors {
        top: edge === "top" || (vertical && (!floating || align === "start"))
        bottom: edge === "bottom" || (vertical && (!floating || align === "end"))
        left: edge === "left" || (!vertical && (!floating || align === "start"))
        right: edge === "right" || (!vertical && (!floating || align === "end"))
    }
    margins { top: gap; bottom: gap; left: gap; right: gap }
    implicitWidth: vertical ? (open ? thick : 4) : Math.max(want, list.implicitWidth + 16)
    implicitHeight: vertical ? Math.max(want, list.implicitHeight + 16) : (open ? thick : 4)

    // where it is on its screen, for the edit mode's outline: inside the band the bar keeps for itself
    readonly property int barBand: Config.barStyle !== "deskpanel" && !Debug.off("bar") ? DeskWidgets.barKeeps : 0
    readonly property rect area: {
        const top = Config.barPosition === "top" ? barBand : 0, bottom = Config.barPosition === "bottom" ? barBand : 0
        const left = Config.barPosition === "left" ? barBand : 0, right = Config.barPosition === "right" ? barBand : 0
        const sw = (targetScreen ? targetScreen.width : 0) - left - right, sh = (targetScreen ? targetScreen.height : 0) - top - bottom
        const w = vertical ? thick : (anchors.left && anchors.right ? sw - 2 * gap : implicitWidth)
        const h = vertical ? (anchors.top && anchors.bottom ? sh - 2 * gap : implicitHeight) : thick
        const x = edge === "right" ? sw - gap - w : edge === "left" ? gap : align === "start" || !floating ? gap : align === "end" ? sw - gap - w : (sw - w) / 2
        const y = edge === "bottom" ? sh - gap - h : edge === "top" ? gap : align === "start" || !floating ? gap : align === "end" ? sh - gap - h : (sh - h) / 2
        return Qt.rect(x + left, y + top, w, h)
    }
    onAreaChanged: if (targetScreen) DeskWidgets.panelArea(panelId, targetScreen.name, area)
    Component.onCompleted: { if (targetScreen) DeskWidgets.panelArea(panelId, targetScreen.name, area); DeskWidgets.hold(heldAs, root) }
    Component.onDestruction: DeskWidgets.unhold(heldAs, root)

    HoverHandler { id: hover }

    Rectangle {
        id: box
        anchors.fill: parent
        visible: root.open
        radius: root.floating ? Math.max(Theme.radius, 10) : 0
        color: Theme.aeroBar ? Qt.alpha(Qt.darker(Config.glassTint, 1.7), 0.88) : Theme.glassBar          // the bar's ink is light on it
        border.width: root.floating ? 1 : 0
        border.color: Theme.lineDim
    }
    Rectangle {
        // the strip an autohidden panel leaves
        anchors.fill: parent
        visible: !root.open
        color: Theme.accent
        opacity: 0.5
    }

    Grid {
        id: list
        visible: root.open
        anchors.centerIn: parent
        flow: root.vertical ? Grid.TopToBottom : Grid.LeftToRight
        columns: root.vertical ? 1 : 1000
        spacing: 4
        horizontalItemAlignment: Grid.AlignHCenter
        verticalItemAlignment: Grid.AlignVCenter
        Repeater {
            id: blockRepeater
            model: root.blocks
            PanelBlock {
                required property var modelData
                kind: String(modelData)
                host: root
            }
        }
    }

    // the bar's own popups, hung from this panel
    PanelPopups { id: popups; host: root; from: root.panelId; names: root.blocks }
    // the popup of this panel's that is open, for tests (shell.qml desk panelPopup)
    function shownPopup() { return popups.shown() }
    Connections {
        target: Ui
        // where the calendar hangs from, for tests (Ui.anchorOf), when this panel opened it
        function onAnchorAsked(name) {
            if (name !== "calendar" || Ui.popupFrom !== root.panelId || Ui.targetScreen !== root.targetScreen || !root.cells.clock) return
            Ui.popupAnchor = Object.assign({ name: name, screen: root.targetScreen ? root.targetScreen.name : "", position: root.edge, from: root.panelId }, root.onScreen(root.cells.clock))
        }
    }
}
