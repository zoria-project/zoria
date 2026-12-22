// Popups.qml — notification stack under the bar, right side. Hidden while the center is open.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import qs.config
import qs.services

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]

    readonly property bool atBottom: Config.barPosition === "bottom"
    // Balloons rise from the tray: bottom right, above the bar, with room for the tail.
    anchors { top: !atBottom; bottom: atBottom; right: true }
    margins {
        top: Config.barPosition === "top" ? Config.barHeight + 2 * Config.barMargin : 2 * Config.barMargin
        bottom: Config.barHeight + Theme.shadow + Config.barMargin + (Config.notificationStyle === "balloon" ? 10 : 6)
        right: Config.barMargin + (Config.barPosition === "right" ? DeskWidgets.barKeeps : 0)      // beside a bar on the right edge (ROADMAP 7.2)
    }
    exclusionMode: ExclusionMode.Ignore
    // tonal: the cards keep their soft shadow (room for it inside the window) and line up with the floating panel's edge
    readonly property int inset: Theme.tonal && Theme.shadowBlur > 0 ? Theme.shadow : 0
    implicitWidth: 400 + 2 * inset
    implicitHeight: Math.max(1, stack.implicitHeight + 2 * inset)
    color: "transparent"
    // a critical warning's card stays pinned on top (services/Alerts.qml), the sidebar open or not
    visible: (Alerts.shown.length > 0 || root.shown.length > 0) && !Debug.off("popups")

    WlrLayershell.namespace: "zoria-notifications"
    WlrLayershell.layer: WlrLayer.Overlay
    // The keyboard comes here only for an answer. On Wayfire, once it has come, a click elsewhere takes it away again
    // (OnDemand). Hyprland gives it back to the window beneath as soon as Exclusive is let go, so what is typed would land
    // there: Exclusive stays, and its focus grab says when something else was clicked. Elsewhere it stays until Esc.
    WlrLayershell.keyboardFocus: !writing ? WlrKeyboardFocus.None : settled && Compositor.wayfire ? WlrKeyboardFocus.OnDemand : WlrKeyboardFocus.Exclusive
    readonly property bool writing: visible && !!Notifs.replying && shown.indexOf(Notifs.replying) >= 0
    property bool settled: false
    onWritingChanged: { settled = false; if (writing) settle.restart(); else settle.stop() }
    Timer { id: settle; interval: 300; onTriggered: root.settled = true }
    HyprlandFocusGrab {
        windows: [root]
        active: root.writing && root.settled && Compositor.hyprland
        onCleared: if (root.writing) Notifs.endReply()         // the text is kept with the notice
    }
    // what is left of a reply shows over the open sidebar as well: it may hold a text that was not sent
    readonly property var shown: Ui.sidebar ? Notifs.visiblePopups.filter(n => n.isReceipt) : Notifs.visiblePopups

    ColumnLayout {
        id: stack
        anchors.left: parent.left; anchors.right: parent.right
        anchors.margins: root.inset
        anchors.top: !root.atBottom ? parent.top : undefined
        anchors.bottom: root.atBottom ? parent.bottom : undefined
        spacing: Theme.gap

        Repeater {
            model: Alerts.shown
            AlertCard {
                required property var modelData
                Layout.fillWidth: true
                alert: modelData
            }
        }
        Repeater {
            model: ScriptModel { values: root.shown }           // a new notice leaves the other cards as they are
            Loader {
                id: slot
                required property var modelData
                Layout.fillWidth: true
                sourceComponent: modelData && modelData.isReceipt ? receiptCard : noticeCard
                Component { id: noticeCard; NotificationCard { notif: slot.modelData; popup: true } }
                Component { id: receiptCard; ReceiptCard { receipt: slot.modelData } }
            }
        }
    }
}
