// GroupWindows.qml — the Program Manager's group windows (PRESETS 13.8): each application category is a small window inside the
// Program Manager, with a system box, a title bar and its icons. The active group has the navy title bar. A click on a title makes a
// group active; a double-click on an icon starts the application. Groups come from the launcher's own categories.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

Flickable {
    id: root
    required property var launcher
    clip: true
    contentWidth: width
    contentHeight: flow.implicitHeight + 12
    boundsBehavior: Flickable.StopAtBounds

    readonly property var groups: {
        const out = [{ label: "FAVORITES", apps: launcher.pinnedApps }]
        for (const g of launcher.categoryGroups) out.push({ label: g.label, apps: launcher.apps.filter(e => launcher.categoryFor(e) === g.label) })
        return out.filter(g => g.apps.length > 0)
    }
    readonly property int frameW: Math.max(260, Math.floor((width - 12 - 8) / 2))     // two across, with the Flow spacing

    Flow {
        id: flow
        x: 6; y: 6; width: root.width - 12
        spacing: 8
        Repeater {
            model: root.groups
            Rectangle {
                id: group
                required property var modelData
                readonly property bool active: root.launcher.plasmaCategory === modelData.label
                width: root.frameW; height: 168
                color: Theme.bgAlt                                     // the group's client area: white
                border.width: 2; border.color: "#000000"
                Rectangle {                                            // title bar
                    id: bar
                    x: 2; y: 2; width: parent.width - 4; height: 20
                    color: group.active ? Theme.accent : Theme.bgAlt
                    Rectangle { x: 0; y: 0; width: 20; height: 20; color: Theme.bgRaised; border.width: 1; border.color: "#000000"   // system box
                        Rectangle { anchors.centerIn: parent; width: 9; height: 2; color: "#000000" } }
                    Text {
                        anchors.centerIn: parent
                        text: group.modelData.label.charAt(0) + group.modelData.label.slice(1).toLowerCase()
                        color: group.active ? Theme.onAccent : Theme.fg
                        font.family: Theme.font; font.pixelSize: Theme.fontNormal; font.bold: true
                    }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: "#000000" }
                    MouseArea { anchors.fill: parent; onClicked: root.launcher.plasmaCategory = group.modelData.label }
                }
                Flow {
                    x: 8; y: 28; width: parent.width - 16; height: parent.height - 34
                    clip: true
                    Repeater {
                        model: group.modelData.apps.slice(0, 12)
                        Item {
                            id: cell
                            required property var modelData
                            width: 74; height: 66
                            AppIcon {
                                x: (parent.width - 32) / 2; y: 2; width: 32; height: 32
                                source: Quickshell.iconPath(cell.modelData.icon, "application-x-executable")
                                fallbackText: cell.modelData.name
                                ink: Theme.fg
                            }
                            Text {
                                x: 2; y: 38; width: parent.width - 4
                                text: cell.modelData.name; elide: Text.ElideRight; wrapMode: Text.NoWrap
                                horizontalAlignment: Text.AlignHCenter
                                color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: root.launcher.plasmaCategory = group.modelData.label
                                onDoubleClicked: root.launcher.launchApp(cell.modelData)
                            }
                        }
                    }
                }
            }
        }
    }
}
