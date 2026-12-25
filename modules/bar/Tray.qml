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
    // glass (the glass taskbar): the icons in their own colours, small, a lit glass box under the pointer; more than
    // `fold` of them are kept behind a chevron until it is clicked
    readonly property bool glass: Theme.aeroBar && !keys
    property int fold: 4
    property bool unfolded: false
    readonly property var all: SystemTray.items.values || []
    property bool compact: false
    readonly property bool folding: (glass || compact) && all.length > fold
    property int across: 0                       // on a side bar: so many in a row
    rows: across > 0 ? -1 : keys ? 2 : 1
    columns: across > 0 ? across : -1
    flow: across > 0 ? Grid.LeftToRight : Grid.TopToBottom
    spacing: keys ? 3 : 4

    Item {                                 // the chevron: show the icons kept back, or put them away again
        visible: root.folding
        width: 16; height: 30
        Accessible.role: Accessible.Button
        Accessible.name: root.unfolded ? "Hide icons" : "Show hidden icons"
        Rectangle { anchors.fill: parent; anchors.topMargin: 4; anchors.bottomMargin: 4; radius: 2
                    color: chevron.containsMouse ? Qt.alpha("white", 0.16) : "transparent"; border.width: chevron.containsMouse ? 1 : 0; border.color: Qt.alpha("white", 0.55) }
        Text { anchors.centerIn: parent; text: root.unfolded ? "▸" : "◂"; rotation: 90; color: Theme.barInk; font.pixelSize: 9 }
        MouseArea { id: chevron; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.unfolded = !root.unfolded }
    }
    Repeater {
        model: root.folding && !root.unfolded ? root.all.slice(root.all.length - root.fold) : root.all

        Item {
            id: trayItem
            required property var modelData
            width: root.keys ? root.keySide : (root.glass || root.compact) ? 24 : 26
            height: root.keys ? root.keySide : 30
            readonly property bool sunk: root.keys && trayMouse.pressed

            Rectangle {
                anchors.fill: parent
                color: root.keys ? (trayItem.sunk ? Qt.darker(root.keyFace, 1.06) : trayMouse.containsMouse ? Qt.lighter(root.keyFace, 1.05) : root.keyFace)
                     : root.glass ? (trayMouse.containsMouse ? Qt.alpha("white", 0.16) : "transparent")
                     : trayMouse.containsMouse ? Theme.bgRaised : "transparent"
                anchors.topMargin: root.glass ? 4 : 0
                anchors.bottomMargin: root.glass ? 4 : 0
                radius: root.glass ? 2 : root.keys ? 0 : Math.min(Theme.hl, height / 2)
                border.width: root.glass && trayMouse.containsMouse ? 1 : 0
                border.color: Qt.alpha("white", 0.55)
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
                ink: root.keys || (trayMouse.containsMouse && !Theme.aeroBar) ? Theme.fg : Theme.barInk
                anchors.centerIn: parent
                anchors.verticalCenterOffset: trayItem.sunk ? 1 : 0
                width: root.keys ? Math.max(12, root.keySide - 2 * root.keyEdge - 8) : (root.glass || root.compact) ? 16 : 18
                // a program's own tray picture is not a silhouette to be filled with one colour (it came out a white
                // blob); only a symbolic one takes the bar's ink
                mono: false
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
