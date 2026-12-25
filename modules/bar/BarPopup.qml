// BarPopup.qml — dropdown under a bar item. Opened through Ui.togglePopup(name, screen),
// closes on outside click (grabFocus) or Esc.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PopupWindow {
    id: root
    required property var barWindow
    required property string name
    property Item anchorItem: null
    property int popupWidth: 380
    default property alias content: inner.data
    property string title: ""

    PopupPlacement {
        id: placement
        anchorWindow: root.barWindow
        requestedWidth: Theme.px(root.popupWidth)
        requestedHeight: inner.implicitHeight + 2 * root.inset + root.titleSpace
        gap: placement.breath + root.barClearance
    }
    property int barClearance: 0
    // the same margin on all four sides, and the title's line above the content
    readonly property int inset: Theme.pad + (Theme.aeroBar ? 6 : 0)
    readonly property int titleSpace: title !== "" ? Theme.px(24) : 0
    // who opens it (Ui.popupFrom): "" the bar, a panel's id for one of your own panels (ROADMAP 7.2)
    property string from: ""
    // it opens away from the edge its window stands on: down from a top bar, up from a bottom one, sideways from a side one
    readonly property string edge: placement.edge
    readonly property int away: edge === "bottom" ? Edges.Top : edge === "left" ? Edges.Right : edge === "right" ? Edges.Left : Edges.Bottom
    anchor.item: anchorItem
    anchor.edges: away
    anchor.gravity: away
    anchor.adjustment: PopupAdjustment.All
    anchor.margins.top: placement.upwards ? -placement.anchorMargin : 0
    anchor.margins.bottom: placement.upwards ? 0 : -placement.anchorMargin
    anchor.margins.left: edge === "right" ? -placement.sideMargin : 0
    anchor.margins.right: edge === "left" ? -placement.sideMargin : 0
    implicitWidth: placement.width
    implicitHeight: placement.height
    // A popup that changes size while it is open (Bluetooth or Wi-Fi switched on or off, a list that grows) is shown
    // again at its new size: Wayfire keeps an open xdg_popup at the size it was first given and squeezes the new
    // picture into it. Closed and opened at once, between two frames, with the pointer grab taken again.
    property bool reopening: false
    onImplicitHeightChanged: if (visible && !reopening) reopen.restart()
    onImplicitWidthChanged: if (visible && !reopening) reopen.restart()
    Timer {
        id: reopen
        interval: 60                           // a list that fills in a few steps is shown once, at its last size
        onTriggered: {
            if (!root.visible) return
            root.reopening = true
            root.visible = false
            root.visible = true
            root.reopening = false
        }
    }
    color: "transparent"
    BackgroundEffect.blurRegion: Theme.aeroBar ? popGlass.blurRegion : null
    grabFocus: true
    visible: false

    function sync() {
        if (!wanted()) visible = false
        else if (!visible) Qt.callLater(unfold)
    }
    function wanted() { return Ui.popup === name && Ui.targetScreen === barWindow.screen && Ui.popupFrom === from }
    // only once the popup that was open is gone: made while that one still holds the pointer grab, this one would hang
    // from it instead of the bar and never be drawn (its button lit, nothing under it)
    function unfold() {
        if (visible || !wanted()) return
        barClearance = placement.clearanceOf(anchorItem)
        visible = true
    }
    Connections {
        target: Ui
        function onPopupChanged() { root.sync() }
        function onTargetScreenChanged() { root.sync() }
        function onPopupFromChanged() { root.sync() }
    }
    onVisibleChanged: if (reopening) return; else if (!visible) Ui.popupClosed(name); else enter.restart()
    // it slides out of the bar and fades up when it opens (the compositor closes it at once, so only the way in moves)
    property real enterProgress: 1
    readonly property bool still: Config.motionStyle === "none" || Config.motionDuration <= 0
    NumberAnimation {
        id: enter
        target: root; property: "enterProgress"; from: root.still ? 1 : 0; to: 1
        duration: root.still ? 0 : Config.reducedMotion ? 90 : Math.max(140, Math.round(Config.motionDuration * 0.8))
        easing.type: Config.motionStyle === "mechanical" ? Easing.Linear : Easing.OutCubic
    }

    Box {
        anchors.fill: parent
        opacity: root.enterProgress
        transform: Translate {
            x: Config.reducedMotion || !placement.sideways ? 0 : (1 - root.enterProgress) * (root.edge === "right" ? 10 : -10)
            y: Config.reducedMotion || placement.sideways ? 0 : (1 - root.enterProgress) * (placement.upwards ? 10 : -10)
        }
        brackets: true
        bare: Theme.aeroBar
        color: Theme.aeroBar ? "transparent" : Theme.bg
        shadowEnabled: !Theme.aeroBar
        focus: true
        Keys.onEscapePressed: Ui.popupClosed(root.name)

        GlassFrame {
            id: popGlass
            anchors.fill: parent
            visible: Theme.aeroBar
            opaqueRim: Compositor.wayfire          // Wayfire 0.11 blurs no popup (tests/popup_blur.py)
            body: Theme.bgAlt
        }
        TypeText {
            id: header
            visible: root.title !== ""
            x: root.inset + 2                    // in line with the section names under it
            y: root.inset
            width: parent.width - 2 * x
            elide: Text.ElideRight
            content: Theme.head(root.title)
            color: Theme.fgDim
            font.pixelSize: Theme.fontSmall
            font.bold: true
        }

        Flickable {
            anchors.fill: parent
            anchors.margins: root.inset
            anchors.topMargin: root.inset + root.titleSpace
            contentHeight: inner.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: inner
                width: parent.width
                spacing: 8
            }
        }

        Crt { anchors.fill: parent; z: 50; running: root.visible }
    }
}
