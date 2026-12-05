// PfRow.qml — the IBM 3270 PF-key row (PRESETS 4.8): one row above the operator information row that lists the keys of
// whatever has the screen. Each entry is also a mouse target. The 3270 keys are not bound globally: a bare F3 belongs to the app.
// It lives inside the bar window (two rows tall) so its place above the OIA never depends on layer ordering.
import QtQuick
import qs.config
import qs.services
import qs.components

Item {
    id: root
    height: Cell.h

    // [label, action]
    readonly property var keys: Ui.launcher ? [["ENTER=Run", null], ["PF3=End", () => { Ui.launcher = false }], ["PF12=Cancel", () => { Ui.launcher = false }]]
        : Ui.sidebar ? [["PF3=End", () => Ui.closeSidebar()], ["PF12=Cancel", () => Ui.closeSidebar()]]
        : Ui.admin ? [["PF3=End", () => { Ui.admin = false }], ["PF12=Cancel", () => { Ui.admin = false }]]
        : [["PF1=Help", () => Ui.toggleHelp()], ["PF2=Control", () => Ui.toggleSidebar()], ["PF3=Run", () => Ui.toggleLauncher()], ["PF4=Admin", () => Ui.toggleAdmin()]]

    Row {
        x: Cell.w; y: 0; height: Cell.h
        spacing: 0
        Repeater {
            model: root.keys
            Item {
                required property var modelData
                width: (modelData[0].length + 2) * Cell.w; height: Cell.h
                CellText { text: modelData[0]; color: Theme.fg }
                MouseArea { anchors.fill: parent; enabled: !!modelData[1]; cursorShape: Qt.PointingHandCursor; onClicked: modelData[1]() }
            }
        }
    }
}
