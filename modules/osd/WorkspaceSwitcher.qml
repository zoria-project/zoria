// WorkspaceSwitcher.qml — grid overview of workspaces (Meta+Tab).
// Tab/Shift+Tab and the arrow keys move a staged selection without switching the
// visible workspace; Enter/Return confirms it. A click on a cell switches immediately,
// same as the bar's own workspace grid (modules/bar/Workspaces.qml).
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]
    anchors.top: true
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: Ui.workspaces

    WlrLayershell.namespace: "zoria-workspace-switcher"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: visible ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    readonly property int columns: Math.max(1, Config.workspaceColumns || (KWin.count === 4 ? 2 : KWin.count))
    readonly property int rows: Math.max(1, Math.ceil(KWin.count / columns))
    readonly property int cell: 64

    implicitWidth: columns * cell + (columns - 1) * Theme.gap + Theme.pad * 2
    implicitHeight: rows * cell + (rows - 1) * Theme.gap + Theme.pad * 2 + 30
    margins.top: Config.barHeight + Theme.shadow + Config.barMargin * 2 + 16

    property int selected: 1
    onVisibleChanged: if (visible) { selected = KWin.current; scope.forceActiveFocus() }

    function confirm() { KWin.switchTo(root.selected); Ui.workspaces = false }
    function cancel() { Ui.workspaces = false }
    function move(dx, dy) {
        const n = root.selected - 1
        let col = (n % columns + columns) % columns
        let row = Math.floor(n / columns)
        for (let i = 0; i < columns + rows; i++) {                    // over the empty places of the last row
            col = (col + dx + columns) % columns
            row = (row + dy + rows) % rows
            const next = row * columns + col + 1
            if (next >= 1 && next <= KWin.count) { root.selected = next; return }
        }
    }

    Box {
        anchors.fill: parent
        brackets: true
        color: Theme.glassOverlay

        FocusScope {
            id: scope
            anchors.fill: parent
            focus: true
            Keys.onPressed: ev => {
                if (ev.key === Qt.Key_Escape) root.cancel()
                else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) root.confirm()
                else if (ev.key === Qt.Key_Tab || (ev.key === Qt.Key_Right && !(ev.modifiers & Qt.ShiftModifier))) root.move(1, 0)
                else if (ev.key === Qt.Key_Backtab || ev.key === Qt.Key_Left) root.move(-1, 0)
                else if (ev.key === Qt.Key_Down) root.move(0, 1)
                else if (ev.key === Qt.Key_Up) root.move(0, -1)
                else return
                ev.accepted = true
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.pad
                spacing: 6
                Txt {
                    text: "workspaces — tab/arrows select · enter confirm · esc cancel"
                    color: Theme.fgDim
                    font.pixelSize: Theme.fontSmall
                }
                Grid {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    columns: root.columns
                    rowSpacing: Theme.gap
                    columnSpacing: Theme.gap
                    Repeater {
                        model: KWin.count
                        Rectangle {
                            id: cellItem
                            required property int index
                            readonly property int number: index + 1
                            readonly property bool isCurrent: number === KWin.current
                            readonly property bool isSelected: number === root.selected
                            width: root.cell
                            height: root.cell
                            radius: Theme.radius
                            color: isCurrent ? Theme.accent : mouse.containsMouse ? Theme.bgRaised : "transparent"
                            border.width: isSelected ? 3 : Theme.border
                            border.color: isSelected ? Theme.line : (isCurrent ? Theme.accent : Theme.lineDim)

                            Text {
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: cellItem.number
                                color: cellItem.isCurrent ? Theme.onAccent : Theme.fg
                                font.family: Theme.font
                                font.pixelSize: Theme.fontLarge
                                font.bold: cellItem.isSelected
                            }
                            MouseArea {
                                id: mouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: { root.selected = cellItem.number; root.confirm() }
                            }
                        }
                    }
                }
            }
        }
    }
}
