// IconRow.qml — the WINDOWS 3.1 icon row (PRESETS 13.8): minimised windows as 32 px icons with captions along the bottom of
// the desktop. A click selects one (the caption turns navy), a double-click restores the window. The row is empty, and takes
// no input, while nothing is minimised.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    required property var modelData
    screen: modelData
    anchors { bottom: true; left: true; right: true }
    implicitHeight: 64
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    mask: Region { item: strip }
    WlrLayershell.namespace: "revish-iconrow"
    WlrLayershell.layer: WlrLayer.Bottom

    readonly property var minimised: Windows.windows.filter(w => w.id && Windows.isMinimized(w.id))
    property var selected: null

    function iconOf(w) {
        const entry = DesktopEntries.byId(w.cls) || DesktopEntries.heuristicLookup(w.cls)
        const name = entry && entry.icon ? entry.icon : w.cls
        try { return Quickshell.iconPath(String(name), true) || Quickshell.iconPath("application-x-executable", true) } catch (e) { return "" }
    }

    Row {
        id: strip
        x: 16; y: root.height - height - 6
        height: root.minimised.length > 0 ? 54 : 0
        spacing: 10
        Repeater {
            model: root.minimised
            Item {
                id: cell
                required property var modelData
                readonly property bool on: root.selected === modelData.id
                width: 76; height: 54
                AppIcon {
                    x: (parent.width - width) / 2; y: 0; width: 32; height: 32
                    source: root.iconOf(cell.modelData)
                    fallbackText: cell.modelData.cls
                    ink: Theme.fg
                }
                Rectangle {
                    x: 1; y: 36; width: parent.width - 2; height: 16
                    color: cell.on ? Theme.accent : "transparent"
                    Text {
                        anchors.centerIn: parent; width: parent.width - 2
                        text: String(cell.modelData.id.title || cell.modelData.cls)
                        elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
                        color: cell.on ? Theme.onAccent : Theme.fg
                        font.family: Theme.font; font.pixelSize: Math.max(9, Theme.fontSmall)
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: root.selected = cell.modelData.id
                    onDoubleClicked: { Windows.activate(cell.modelData.id); root.selected = null }
                }
            }
        }
    }
}
