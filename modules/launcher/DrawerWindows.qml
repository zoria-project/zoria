// DrawerWindows.qml — the AMIGA Workbench launcher (PRESETS 14.8): the Workbench window shows the application categories as
// drawers. A double-click on a drawer opens its own window on top, with a close box at the left of the title bar and zoom and
// depth boxes at the right. Several drawers can be open at once; a click on a title bar brings that one to the front. The Window
// menu's "by Icon" and "by Name" switch the drawers' contents between an icon view and a list. Categories supply the drawers.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

Item {
    id: root
    required property var launcher
    property var opened: []                  // drawer labels, back to front
    property bool byName: false
    property string zoomed: ""               // a drawer whose window fills the Workbench window

    readonly property var names: ({ ACCESSORIES: "Utilities", DEVELOPMENT: "Tools", SETTINGS: "Prefs", SYSTEM: "System", GAMES: "Games",
                                    GRAPHICS: "Graphics", INTERNET: "Network", MULTIMEDIA: "Multimedia", OFFICE: "Office",
                                    EDUCATION: "Education", FAVORITES: "Favorites", OTHER: "Other" })
    readonly property var drawers: {
        const out = [{ label: "FAVORITES", apps: launcher.pinnedApps }]
        for (const g of launcher.categoryGroups) out.push({ label: g.label, apps: launcher.apps.filter(e => launcher.categoryFor(e) === g.label) })
        return out.filter(d => d.apps.length > 0)
    }
    function title(label) { return names[label] || (label.charAt(0) + label.slice(1).toLowerCase()) }
    function open(label) { const o = opened.filter(l => l !== label); o.push(label); opened = o }
    function close(label) { opened = opened.filter(l => l !== label); if (zoomed === label) zoomed = "" }
    function appsOf(label) { const d = drawers.find(x => x.label === label); return d ? d.apps : [] }
    onVisibleChanged: if (visible) { opened = []; zoomed = ""; byName = false }

    // ---- the view menu of the Workbench window
    Row {
        id: viewMenu
        anchors.right: parent.right; y: 0
        spacing: 6
        Repeater {
            model: [{ t: "by Icon", n: false }, { t: "by Name", n: true }]
            Rectangle {
                required property var modelData
                width: vt.implicitWidth + 14; height: 20
                color: root.byName === modelData.n ? Theme.accent : Theme.bgRaised
                border.width: 1; border.color: "#000000"
                Text { id: vt; anchors.centerIn: parent; text: parent.modelData.t; color: root.byName === parent.modelData.n ? Theme.onAccent : Theme.fg
                       font.family: Theme.font; font.pixelSize: Theme.fontSmall }
                MouseArea { anchors.fill: parent; onClicked: root.byName = parent.modelData.n }
            }
        }
    }

    // ---- the drawers on the Workbench window
    GridView {
        id: wb
        x: 0; y: viewMenu.height + 8; width: parent.width; height: parent.height - y
        clip: true
        model: root.drawers
        cellWidth: 100; cellHeight: 84
        delegate: Item {
            id: drawer
            required property var modelData
            readonly property bool on: root.opened.indexOf(modelData.label) >= 0
            width: wb.cellWidth; height: wb.cellHeight
            Item {                                                         // a drawer icon, drawn: the front, a handle, a rim
                x: (parent.width - width) / 2; y: 4; width: 44; height: 34
                Rectangle { x: 0; y: 0; width: 44; height: 8; color: drawer.on ? Theme.accent : Theme.bgRaised; border.width: 1; border.color: "#000000" }
                Rectangle { x: 0; y: 7; width: 44; height: 27; color: drawer.on ? Theme.accent : Theme.bgRaised; border.width: 2; border.color: "#000000" }
                Rectangle { x: 16; y: 16; width: 12; height: 6; color: "#000000" }
            }
            Text {
                x: 2; y: 44; width: parent.width - 4
                text: root.title(drawer.modelData.label)
                horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal
            }
            MouseArea { anchors.fill: parent; onDoubleClicked: root.open(drawer.modelData.label) }
        }
    }

    // ---- the open drawer windows
    Repeater {
        model: root.opened
        Rectangle {
            id: win
            required property string modelData
            required property int index
            readonly property bool front: index === root.opened.length - 1
            readonly property bool full: root.zoomed === modelData
            x: full ? 0 : 30 + index * 34
            y: full ? viewMenu.height + 8 : 56 + index * 28
            width: full ? root.width : Math.min(root.width - x - 6, 360)
            height: full ? root.height - y : Math.min(root.height - y - 6, 230)
            z: index
            color: Theme.bgAlt; border.width: 2; border.color: "#000000"

            Rectangle {                                                   // the title bar
                id: tbar
                x: 2; y: 2; width: parent.width - 4; height: 20
                color: win.front ? Theme.amber : Theme.bgRaised            // the active title: Workbench blue
                Rectangle {                                               // close box, left
                    x: 0; y: 0; width: 20; height: 20; color: Theme.bgRaised; border.width: 1; border.color: "#000000"
                    Rectangle { anchors.centerIn: parent; width: 8; height: 8; color: "transparent"; border.width: 1; border.color: "#000000" }
                    MouseArea { anchors.fill: parent; onClicked: root.close(win.modelData) }
                }
                Text { anchors.centerIn: parent; text: root.title(win.modelData); color: win.front ? Theme.onAccent : Theme.fg
                       font.family: Theme.font; font.pixelSize: Theme.fontNormal; font.bold: true }
                Row {                                                     // zoom and depth boxes, right
                    anchors.right: parent.right; height: parent.height
                    Rectangle { width: 20; height: 20; color: Theme.bgRaised; border.width: 1; border.color: "#000000"
                        Rectangle { x: 5; y: 5; width: 10; height: 10; color: "transparent"; border.width: 1; border.color: "#000000" }
                        MouseArea { anchors.fill: parent; onClicked: root.zoomed = win.full ? "" : win.modelData } }
                    Rectangle { width: 20; height: 20; color: Theme.bgRaised; border.width: 1; border.color: "#000000"
                        Rectangle { x: 4; y: 4; width: 8; height: 8; color: "transparent"; border.width: 1; border.color: "#000000" }
                        Rectangle { x: 8; y: 8; width: 8; height: 8; color: Theme.bgRaised; border.width: 1; border.color: "#000000" }
                        MouseArea { anchors.fill: parent; onClicked: { const o = root.opened.filter(l => l !== win.modelData); o.unshift(win.modelData); root.opened = o } } }
                }
                MouseArea { x: 20; width: parent.width - 60; height: parent.height
                            onClicked: root.open(win.modelData) }
            }
            // contents: icons or a list
            Flickable {
                x: 6; y: 28; width: parent.width - 12; height: parent.height - 34
                clip: true; contentWidth: width; contentHeight: root.byName ? nameCol.implicitHeight : iconFlow.implicitHeight
                Flow {
                    id: iconFlow
                    visible: !root.byName
                    width: parent.width
                    Repeater {
                        model: root.byName ? [] : root.appsOf(win.modelData)
                        Item {
                            id: cell
                            required property var modelData
                            width: Theme.px(88); height: Theme.px(76)
                            AppIcon { x: (parent.width - width) / 2; y: 2; width: Theme.px(40); height: Theme.px(40)
                                      source: root.launcher.iconPathFor(cell.modelData.icon); fallbackText: cell.modelData.name
                                      iconHint: cell.modelData.icon + " " + cell.modelData.id; ink: Theme.fg }
                            Text { x: 2; y: Theme.px(45); width: parent.width - 4; text: cell.modelData.name; elide: Text.ElideRight
                                   horizontalAlignment: Text.AlignHCenter; color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall }
                            MouseArea { anchors.fill: parent; onClicked: root.open(win.modelData); onDoubleClicked: root.launcher.launchApp(cell.modelData) }
                        }
                    }
                }
                Column {
                    id: nameCol
                    visible: root.byName
                    width: parent.width
                    Repeater {
                        model: root.byName ? root.appsOf(win.modelData).slice().sort((a, b) => a.name.localeCompare(b.name)) : []
                        Rectangle {
                            id: line
                            required property var modelData
                            width: parent.width; height: 20
                            color: lineMouse.containsMouse ? Theme.accent : "transparent"
                            Text { x: 6; anchors.verticalCenter: parent.verticalCenter; text: line.modelData.name
                                   color: lineMouse.containsMouse ? Theme.onAccent : Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal }
                            MouseArea { id: lineMouse; anchors.fill: parent; hoverEnabled: true; onDoubleClicked: root.launcher.launchApp(line.modelData) }
                        }
                    }
                }
            }
        }
    }
}
