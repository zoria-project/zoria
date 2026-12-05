// ScanInspector.qml — the "inspector" scanner style's panel (SLAB WORKSPACE): a window of its own in the corner, its
// black title strip reading "Inspector", that tells everything about the window you clicked: name and icon, the
// process and how many it started, processor, memory, connections, how long it has run, its workspace and state, with
// Menu, Kill and Close at the bottom. With nothing chosen it lists what costs most, a click on a row chooses it.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Item {
    id: insp
    readonly property var win: Scan.targetWin
    signal menuWanted(var win, real x, real y)
    width: 292
    height: title.height + body.implicitHeight + 2

    Rectangle { x: 4; y: 4; width: parent.width; height: parent.height; color: Theme.alpha("#000000", 0.35) }
    Rectangle {
        id: title
        width: parent.width; height: 22
        color: Theme.fg
        Txt { anchors.centerIn: parent; text: "Inspector"; color: Theme.bgAlt; font.family: Theme.fontDisplay; font.bold: true; font.pixelSize: Theme.fontSmall + 1 }
        Rectangle {                                     // the close box
            anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter
            width: 15; height: 15
            color: Theme.panel
            Rectangle { width: parent.width; height: 1; color: Theme.bevelLight }
            Rectangle { width: 1; height: parent.height; color: Theme.bevelLight }
            Rectangle { y: parent.height - 1; width: parent.width; height: 1; color: Theme.bevelDark }
            Rectangle { x: parent.width - 1; width: 1; height: parent.height; color: Theme.bevelDark }
            Txt { anchors.centerIn: parent; text: "×"; color: Theme.fg; font.pixelSize: 13; font.bold: true }
            MouseArea { anchors.fill: parent; onClicked: Ui.scanner = false }
        }
    }
    Box {
        id: bodyBox
        y: title.height
        width: parent.width
        height: body.implicitHeight + 2
        shadowEnabled: false
        color: Theme.panel
        ColumnLayout {
            id: body
            x: 12; y: 10
            width: parent.width - 24
            spacing: 6

            // ------------------------------------------------------------------------ a window chosen
            RowLayout {
                visible: !!insp.win
                spacing: 10
                AppIcon {
                    Layout.preferredWidth: 48; Layout.preferredHeight: 48
                    source: insp.win ? Scan.iconOf(insp.win.app) : ""
                    fallbackText: insp.win ? Scan.appName(insp.win.app) : ""
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Txt { Layout.fillWidth: true; elide: Text.ElideRight; text: insp.win ? Scan.appName(insp.win.app) : ""; font.family: Theme.fontDisplay; font.bold: true; font.pixelSize: Theme.fontLarge }
                    Txt { Layout.fillWidth: true; text: insp.win ? insp.win.title : ""; color: Theme.fgDim; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall }
                }
            }
            Rectangle { visible: !!insp.win; Layout.fillWidth: true; height: 2; color: Theme.bevelDark; Rectangle { y: 1; width: parent.width; height: 1; color: Theme.bevelLight } }
            GridLayout {
                visible: !!insp.win
                columns: 2
                columnSpacing: 8; rowSpacing: 3
                Layout.fillWidth: true
                Repeater {
                    model: insp.win ? [
                        ["Process", insp.win.pid > 0 ? insp.win.pid + (insp.win.procs > 1 ? "  + " + (insp.win.procs - 1) + " more" : "") + (insp.win.guessed ? "  (by name)" : "") : "unknown"],
                        ["Processor", Scan.percent(insp.win.cpu) + (Scan.heavy(insp.win) ? "  — the most" : "")],
                        ["Memory", Scan.size(insp.win.mem) + " private"],
                        ["Network", insp.win.conns + (insp.win.conns === 1 ? " connection" : " connections")],
                        ["Running", Scan.plainAge(insp.win.up)],
                        ["Workspace", insp.win.ws > 0 ? String(insp.win.ws) : "—"],
                        ["State", [insp.win.floating && Scan.can.float ? "floating" : Scan.can.float ? "tiled" : "", insp.win.pinned ? "on every workspace" : "", insp.win.above ? "on top" : "", insp.win.fullscreen ? "full screen" : ""].filter(s => s).join(", ") || "—"]
                    ] : []
                    delegate: Item {
                        required property var modelData
                        Layout.columnSpan: 2
                        Layout.fillWidth: true
                        implicitHeight: valueText.implicitHeight
                        Txt { width: 78; horizontalAlignment: Text.AlignRight; text: parent.modelData[0] + ":"; color: Theme.fgDim; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall }
                        Txt { id: valueText; x: 86; width: parent.width - 86; elide: Text.ElideRight; text: parent.modelData[1]; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall
                              color: parent.modelData[0] === "Processor" && Scan.heavy(insp.win) ? Theme.critical : Theme.fg }
                    }
                }
            }
            RowLayout {
                visible: !!insp.win
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 6
                Item { Layout.fillWidth: true }
                Btn { label: "Menu…"; onClicked: { const p = mapToItem(null, 0, height); insp.menuWanted(insp.win, p.x, p.y) } }
                Btn { label: "Kill"; danger: true; confirm: true; confirmLabel: "Sure?"; enabled: !!insp.win && Scan.can.kill && insp.win.pid > 0 && !insp.win.guessed; onClicked: Scan.run("kill", insp.win) }
                Btn { label: "Close"; onClicked: Scan.run("close", insp.win) }
            }

            // ------------------------------------------------------------------------ nothing chosen
            Txt {
                visible: !insp.win
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: !Scan.ready ? "Looking…" : Scan.placed ? "Click a window to inspect it, right-click it for its menu."
                                                             : "Choose a window in the list, right-click it for its menu."
                color: Theme.fgDim; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall
            }
            Repeater {
                model: insp.win || !Scan.placed ? [] : Scan.windows.slice().sort((a, b) => (b.cpu || 0) - (a.cpu || 0)).slice(0, 6)   // the list says it already where there is one
                delegate: Item {
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: 20
                    Rectangle { anchors.fill: parent; color: rowMouse.containsMouse ? Theme.bgAlt : "transparent" }
                    Txt { x: 4; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 120; elide: Text.ElideRight; text: Scan.appName(parent.modelData.app); font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall; font.bold: Scan.heavy(parent.modelData) }
                    Txt { anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter; text: Scan.percent(parent.modelData.cpu) + "   " + Scan.size(parent.modelData.mem); color: Scan.heavy(parent.modelData) ? Theme.critical : Theme.fgDim; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall }
                    MouseArea { id: rowMouse; anchors.fill: parent; hoverEnabled: true; onClicked: Scan.target = parent.modelData.id }
                }
            }
            Item { implicitHeight: 4 }
        }
    }
    Rectangle { width: parent.width; height: parent.height; color: "transparent"; border.width: 1; border.color: Theme.line }
}
