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
        requestedHeight: inner.implicitHeight + 2 * Theme.pad + (root.title !== "" ? Theme.px(26) : 0)
        gap: placement.breath + root.barClearance
    }
    property int barClearance: 0
    anchor.item: anchorItem
    anchor.edges: placement.upwards ? Edges.Top : Edges.Bottom
    anchor.gravity: placement.upwards ? Edges.Top : Edges.Bottom
    anchor.adjustment: PopupAdjustment.All
    anchor.margins.top: placement.upwards ? -placement.anchorMargin : 0
    anchor.margins.bottom: placement.upwards ? 0 : -placement.anchorMargin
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
        const want = Ui.popup === name && Ui.targetScreen === barWindow.screen
        if (want && !visible) barClearance = placement.clearanceOf(anchorItem)
        visible = want
    }
    Connections {
        target: Ui
        function onPopupChanged() { root.sync() }
        function onTargetScreenChanged() { root.sync() }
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
        transform: Translate { y: Config.reducedMotion ? 0 : (1 - root.enterProgress) * (placement.upwards ? 10 : -10) }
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
            x: Theme.pad
            y: 6
            content: root.title
            color: Theme.fgDim
            font.pixelSize: Theme.fontSmall
            font.bold: true
        }

        Flickable {
            anchors.fill: parent
            anchors.margins: Theme.pad + (Theme.aeroBar ? 6 : 0)
            anchors.topMargin: (root.title !== "" ? 26 : Theme.pad) + (Theme.aeroBar ? 6 : 0)
            contentHeight: inner.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: inner
                width: parent.width
                spacing: 6
            }
        }

        Crt { anchors.fill: parent; z: 50; running: root.visible }
    }
}
