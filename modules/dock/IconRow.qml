// IconRow.qml — the WINDOWS 3.1 icon row (PRESETS 13.8): minimised windows as crisp pixel icons with captions along the bottom
// of the desktop. A click selects one (the caption turns navy), a double-click restores the window, a right-click opens its
// window menu (Show / Maximize / Close), and a middle-click closes it.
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
    readonly property int iconPx: Math.max(Theme.px(36), Config.dockIconSize)
    readonly property int rowH: iconPx + Theme.px(32)
    implicitHeight: rowH + Theme.px(12)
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
        height: root.minimised.length > 0 ? root.rowH : 0
        spacing: 12
        Repeater {
            model: root.minimised
            Item {
                id: cell
                required property var modelData
                readonly property bool on: root.selected === modelData.id
                width: Math.max(Theme.px(88), root.iconPx + Theme.px(44))
                height: root.rowH
                AppIcon {
                    x: (parent.width - width) / 2; y: 0
                    width: root.iconPx; height: root.iconPx
                    source: root.iconOf(cell.modelData)
                    fallbackText: cell.modelData.cls
                    iconHint: String(cell.modelData.id.title || "") + " " + cell.modelData.cls
                    ink: Theme.fg
                }
                Rectangle {
                    x: 1; y: root.iconPx + 4
                    width: parent.width - 2; height: Theme.px(20)
                    color: cell.on ? Theme.accent : Qt.alpha(Theme.bgAlt, 0.82)
                    border.width: cell.on ? 1 : 0
                    border.color: cell.on ? Theme.onAccent : "transparent"
                    Text {
                        anchors.centerIn: parent; width: parent.width - 6
                        text: String(cell.modelData.id.title || cell.modelData.cls)
                        elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
                        color: cell.on ? Theme.onAccent : Theme.fg
                        font.family: Theme.font; font.pixelSize: Math.max(10, Theme.fontSmall)
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: ev => {
                        root.selected = cell.modelData.id
                        if (ev.button === Qt.MiddleButton) {
                            Windows.closeWindow(cell.modelData.id)
                            root.selected = null
                        } else if (ev.button === Qt.RightButton) {
                            const pt = cell.mapToItem(null, ev.x, 0)
                            Menus.open(Menus.windowMenu(cell.modelData), pt.x, root.screen.height - root.height - 96, root.screen, "iconrow")
                        }
                    }
                    onDoubleClicked: ev => {
                        if (ev.button === Qt.LeftButton) {
                            Windows.activate(cell.modelData.id)
                            root.selected = null
                        }
                    }
                }
            }
        }
    }
}
