// FKeyBar.qml — the MS-DOS function-key bar (PRESETS 5.8): the last row of the screen, `1Term 2Web 3Files`.
// The digit is grey on black, the label black on cyan; the focused app's label is white, one that is only pinned is grey.
// Every cell is a CellText, so the row is a whole number of cells. Super+F1..F10 (compositor) and a click run the same action.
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
    implicitHeight: Cell.h
    exclusiveZone: Cell.h
    color: Theme.shade
    visible: Config.fkeyBarShow
    WlrLayershell.namespace: "dock"
    WlrLayershell.layer: WlrLayer.Top

    Row {
        x: 0; y: 0; height: Cell.h
        spacing: 0
        Repeater {
            model: FKeys.entries
            Item {
                id: slot
                required property var modelData
                required property int index
                readonly property bool focused: FKeys.activeIn(modelData)
                width: (1 + label.columns + 1) * Cell.w; height: Cell.h
                CellText { id: number; text: String(slot.index + 1 === 10 ? 0 : slot.index + 1); color: Theme.fg }
                CellText {
                    id: label
                    x: Cell.w
                    text: " " + slot.modelData.name + " "
                    reverse: true
                    reverseGround: slot.focused ? Theme.high : slot.modelData.running ? Theme.accent : Theme.fg
                    reverseInk: Theme.onAccent
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: FKeys.press(slot.index + 1) }
            }
        }
    }
}
