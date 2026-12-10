// Tray.qml — system tray (StatusNotifierItem). Left = activate, right = menu, middle = secondary.
// Menus need QApplication mode: "//@ pragma UseQApplication" at the top of shell.qml.
import QtQuick
import Quickshell
import Quickshell.Services.SystemTray
import qs.config
import qs.services
import qs.components

Grid {
    id: root
    required property var barWindow
    // keys (HALCYON's front panel): every item a small raised key of the panel's own bevel, in two rows, pressed in
    // while held; otherwise the flat row of every other bar
    property bool keys: false
    property int keySide: 26
    property int keyEdge: 2
    property color keyFace: Theme.bgRaised
    property color keyLight: Theme.fg
    property color keyDark: Theme.bg
    rows: keys ? 2 : 1
    flow: Grid.TopToBottom
    spacing: keys ? 3 : 4

    Repeater {
        model: SystemTray.items.values || []

        Item {
            id: trayItem
            required property var modelData
            width: root.keys ? root.keySide : 26
            height: root.keys ? root.keySide : 30
            readonly property bool sunk: root.keys && trayMouse.pressed

            Rectangle {
                anchors.fill: parent
                color: root.keys ? (trayItem.sunk ? Qt.darker(root.keyFace, 1.06) : trayMouse.containsMouse ? Qt.lighter(root.keyFace, 1.05) : root.keyFace)
                     : trayMouse.containsMouse ? Theme.bgRaised : "transparent"
            }
            Item {
                visible: root.keys
                anchors.fill: parent
                Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.right: parent.right; height: root.keyEdge; color: trayItem.sunk ? root.keyDark : root.keyLight }
                Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: root.keyEdge; color: trayItem.sunk ? root.keyDark : root.keyLight }
                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: root.keyEdge; color: trayItem.sunk ? root.keyLight : root.keyDark }
                Rectangle { anchors.top: parent.top; anchors.right: parent.right; anchors.bottom: parent.bottom; width: root.keyEdge; color: trayItem.sunk ? root.keyLight : root.keyDark }
            }

            AppIcon {
                ink: root.keys || trayMouse.containsMouse ? Theme.fg : Theme.barInk
                anchors.centerIn: parent
                anchors.verticalCenterOffset: trayItem.sunk ? 1 : 0
                width: root.keys ? Math.max(12, root.keySide - 2 * root.keyEdge - 8) : 18
                height: width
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
