// TaskList.qml — the Windows 3.1 Task List dialog (PRESETS 13.8), Ctrl+Esc: every open window in a list, with Switch To, End Task
// and Cancel. Up / Down choose, Enter switches, Delete ends the task, Esc cancels. A bevelled grey dialog, centred.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]
    anchors { top: true; left: true; right: true; bottom: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: Ui.taskList
    WlrLayershell.namespace: "zoria-tasklist"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.Exclusive
    mask: Region { item: dialog }

    property int sel: 0
    readonly property var tasks: Windows.windows
    onVisibleChanged: if (visible) sel = Math.max(0, tasks.findIndex(w => w.id === Windows.activeId))
    function name(w) { return String((w.id && w.id.title) || w.cls) }
    function switchTo() { const w = tasks[sel]; Ui.taskList = false; if (w) Windows.activate(w.id) }
    function endTask() { const w = tasks[sel]; if (w && w.id) w.id.close() }

    Box {
        id: dialog
        ceremonial: true
        width: 340; height: 268
        x: Math.round((parent.width - width) / 2); y: Math.round((parent.height - height) / 2.4)
        focus: true
        Keys.onPressed: ev => {
            if (ev.key === Qt.Key_Escape) { Ui.taskList = false; ev.accepted = true }
            else if (ev.key === Qt.Key_Down) { root.sel = Math.min(root.tasks.length - 1, root.sel + 1); ev.accepted = true }
            else if (ev.key === Qt.Key_Up) { root.sel = Math.max(0, root.sel - 1); ev.accepted = true }
            else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) { root.switchTo(); ev.accepted = true }
            else if (ev.key === Qt.Key_Delete) { root.endTask(); ev.accepted = true }
        }
        Rectangle {                                                    // title bar with the system box
            x: 2; y: 2; width: parent.width - 4; height: 20; color: Theme.accent
            Rectangle { x: 0; y: 0; width: 20; height: 20; color: Theme.bgRaised; border.width: 1; border.color: Theme.lightInk ? Theme.line : "#000000"
                        Rectangle { anchors.centerIn: parent; width: 9; height: 2; color: Theme.lightInk ? Theme.fg : "#000000" } }
            Text { anchors.centerIn: parent; text: "Task List"; color: Theme.onAccent; font.family: Theme.font; font.pixelSize: Theme.fontNormal; font.bold: true }
        }
        Rectangle {
            x: 14; y: 34; width: parent.width - 28; height: 190
            color: Theme.bgAlt; border.width: 2; border.color: Theme.lightInk ? Theme.line : "#000000"
            ListView {
                anchors.fill: parent; anchors.margins: 2; clip: true
                model: root.tasks; currentIndex: root.sel
                onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    width: ListView.view.width; height: 22; radius: Math.min(Theme.hl, 6)
                    color: index === root.sel ? Theme.accent : "transparent"
                    Text { x: 8; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 16; elide: Text.ElideRight
                           textFormat: Text.PlainText
                           text: root.name(row.modelData) + (row.modelData.id && Windows.isMinimized(row.modelData.id) ? "  (minimised)" : "")
                           color: index === root.sel ? Theme.onAccent : Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal }
                    MouseArea { anchors.fill: parent; onClicked: root.sel = row.index; onDoubleClicked: { root.sel = row.index; root.switchTo() } }
                }
            }
            Text { visible: root.tasks.length === 0; anchors.centerIn: parent; text: "No tasks"; color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontNormal }
        }
        Row {
            x: 14; y: 236; spacing: 8
            Btn { label: "Switch To"; onClicked: root.switchTo() }
            Btn { label: "End Task"; onClicked: root.endTask() }
            Btn { label: "Cancel"; onClicked: Ui.taskList = false }
        }
    }
}
