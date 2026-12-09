// Tray.qml — system tray (StatusNotifierItem). Left = activate, right = menu, middle = secondary.
// Menus need QApplication mode: "//@ pragma UseQApplication" at the top of shell.qml.
import QtQuick
import Quickshell
import Quickshell.Services.SystemTray
import qs.config
import qs.services
import qs.components

Row {
    id: root
    required property var barWindow
    spacing: 4

    Repeater {
        model: SystemTray.items.values || []

        Item {
            id: trayItem
            required property var modelData
            width: 26
            height: 30

            Rectangle {
                anchors.fill: parent
                color: trayMouse.containsMouse ? Theme.bgRaised : "transparent"
            }

            AppIcon {
                        ink: trayMouse.containsMouse ? Theme.fg : Theme.barInk
                anchors.centerIn: parent
                width: 18
                height: 18
                source: trayItem.modelData.icon
                iconHint: trayItem.modelData.title || trayItem.modelData.id || ""
            }

            MouseArea {
                id: trayMouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                onContainsMouseChanged: Ui.middleHover(trayMouse, containsMouse, () => trayItem.modelData.secondaryActivate())   // the compositor has the button
                cursorShape: Qt.PointingHandCursor
                onClicked: ev => {
                    const item = trayItem.modelData
                    if (ev.button === Qt.MiddleButton) {
                        item.secondaryActivate()
                    } else if (ev.button === Qt.RightButton && item.hasMenu) {
                        const p = trayItem.mapToItem(null, 0, trayItem.height)
                        item.display(root.barWindow, p.x, p.y + 8)
                    } else {
                        item.activate()
                    }
                }
                onWheel: ev => trayItem.modelData.scroll(ev.angleDelta.y, false)
            }
        }
    }
}
