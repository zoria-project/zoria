// ScanList.qml — the scanner where the compositor does not say where windows are (labwc, KWin): the windows the shell
// knows as a list, each with the load of the program its id names, the costliest marked. A click chooses one, a right
// click opens its menu, a double click brings it forward. The program behind a window is found by name here, so Kill
// stays off.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Item {
    id: list
    property bool hud: true
    signal menuWanted(var win, real x, real y)
    width: 560
    height: head.height + rows.implicitHeight + 16

    Rectangle { visible: !list.hud; x: 4; y: 4; width: parent.width; height: parent.height; color: Theme.alpha("#000000", 0.35) }
    Rectangle {
        anchors.fill: parent
        color: list.hud ? Theme.alpha(Theme.bg, 0.94) : Theme.panel
        border.width: 1
        border.color: list.hud ? Theme.alpha(Theme.markInk, 0.5) : Theme.line
    }
    Rectangle {
        id: head
        width: parent.width; height: 24
        color: list.hud ? "transparent" : Theme.fg
        Txt {
            x: 10; anchors.verticalCenter: parent.verticalCenter
            text: list.hud ? "SCAN // " + Scan.windows.length + " WINDOWS" : "Windows"
            color: list.hud ? Theme.markInk : Theme.bgAlt
            font.family: list.hud ? Theme.terminalFont : Theme.fontDisplay; font.bold: true; font.pixelSize: Theme.fontSmall + 1
        }
        Txt {
            anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
            text: list.hud ? "CPU   MEM   NET   UP" : "Processor  Memory"
            color: list.hud ? Theme.fgDim : Theme.bgAlt
            font.family: list.hud ? Theme.terminalFont : Theme.fontDisplay; font.pixelSize: Theme.fontSmall - 1
        }
        Rectangle { visible: list.hud; anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.alpha(Theme.markInk, 0.4) }
    }
    ColumnLayout {
        id: rows
        y: head.height + 6
        x: 6; width: parent.width - 12
        spacing: 1
        Repeater {
            model: Scan.windows
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool chosen: Scan.target === modelData.id
                readonly property bool heavy: Scan.heavy(modelData)
                Layout.fillWidth: true
                implicitHeight: 24
                color: chosen ? (list.hud ? Theme.markInk : Theme.bgAlt) : mouse.containsMouse ? (list.hud ? Theme.alpha(Theme.markInk, 0.1) : Theme.alpha(Theme.bgAlt, 0.5)) : "transparent"
                readonly property color ink: chosen && list.hud ? Theme.bg : heavy ? Theme.critical : Theme.fg
                Rectangle { visible: row.heavy; width: 3; height: parent.height; color: Theme.critical }
                Txt {
                    x: 10; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - stats.width - 30; elide: Text.ElideRight
                    // several of one program: each line carries all of them (they cannot be told apart here)
                    text: (list.hud ? Scan.appName(row.modelData.app).toUpperCase() : Scan.appName(row.modelData.app))
                          + (row.modelData.instances > 1 ? " ×" + row.modelData.instances : "") + "  " + row.modelData.title
                    color: row.ink; font.family: list.hud ? Theme.terminalFont : Theme.fontDisplay; font.pixelSize: Theme.fontSmall
                }
                Txt {
                    id: stats
                    anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                    text: list.hud ? Scan.percent(row.modelData.cpu) + "  " + Scan.size(row.modelData.mem) + "  " + row.modelData.conns + "  " + Scan.age(row.modelData.up).toUpperCase()
                                   : Scan.percent(row.modelData.cpu) + "   " + Scan.size(row.modelData.mem)
                    color: row.ink; font.family: list.hud ? Theme.terminalFont : Theme.fontDisplay; font.pixelSize: Theme.fontSmall
                }
                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: ev => {
                        Scan.target = row.modelData.id
                        if (ev.button === Qt.RightButton) { const p = mapToItem(null, ev.x, ev.y); list.menuWanted(row.modelData, p.x, p.y) }
                    }
                    onDoubleClicked: { Scan.focus(row.modelData); Ui.scanner = false }
                }
            }
        }
        Txt {
            visible: Scan.windows.length === 0
            Layout.fillWidth: true; Layout.margins: 8
            text: Scan.ready ? "No windows." : "Looking…"
            color: Theme.fgDim; font.pixelSize: Theme.fontSmall
        }
    }
}
