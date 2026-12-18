// Popups.qml — notification stack under the bar, right side. Hidden while the center is open.
import QtQuick
import QtQuick.Layouts
import Quickshell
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
    visible: (Alerts.shown.length > 0 || Notifs.visiblePopups.length > 0 && !Ui.sidebar) && !Debug.off("popups")

    WlrLayershell.namespace: "revish-notifications"
    WlrLayershell.layer: WlrLayer.Overlay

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
            model: Ui.sidebar ? [] : Notifs.visiblePopups
            NotificationCard {
                required property var modelData
                Layout.fillWidth: true
                notif: modelData
                popup: true
            }
        }
    }
}
