// WindowPanel.qml — TASKS, the window list (ROADMAP 63): a small box in the middle of the screen, always (the user,
// 2026-12-09). A layer of the shell's own, not a window the compositor places: so it is in the centre on every
// compositor and under every placement policy, takes the keyboard while it is open, and is never in its own list.
// What it shows and does is WindowList.qml.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    readonly property bool open: Panels.loaded && Panels.isOpen("windows")
    screen: Ui.targetScreen || Quickshell.screens[0]
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: rev.shown
    WlrLayershell.namespace: "revish-tasks"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: open ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    Reveal { id: rev; open: root.open; edge: "center" }

    MouseArea { anchors.fill: parent; onClicked: Panels.setOpen("windows", false) }      // a click beside it closes it

    Box {
        id: box
        anchors.centerIn: parent
        width: Math.min(parent.width - 40, Theme.px(440))
        opacity: rev.progress
        scale: rev.scale
        height: Math.min(parent.height * 0.7, head.implicitHeight + Math.max(tasks.rowHeight, tasks.implicitHeight) + 3 * Theme.pad)
        MouseArea { anchors.fill: parent }                                               // not through the box
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.pad
            spacing: Theme.pad
            RowLayout {
                id: head
                Layout.fillWidth: true
                Txt { text: Theme.say("TASKS"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                Item { Layout.fillWidth: true }
                Txt { text: tasks.sortedWindows.length === 0 ? "no other window" : "1\u20139 goes there  \u00B7  letters find"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
            }
            WindowList {
                id: tasks
                Layout.fillWidth: true
                Layout.fillHeight: true
                shown: root.open
            }
        }
    }
}
