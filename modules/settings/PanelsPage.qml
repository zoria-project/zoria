// PanelsPage.qml — Settings → Apps → Panels (ROADMAP 24): every panel of the shell in your order, each with a switch.
// A panel switched off leaves the menus (bar → PANELS, the launcher's ":", the shortcut list) and cannot be opened;
// the arrows move it in those menus. The ones that run as a process of their own (services/Panels.qml, hosted) can
// be kept in the tray: closed, they stay running unseen and open again at once, at the cost of their memory.
// All of it is kept with the other settings (Config.panelsOff, panelsOrder, panelsTray).
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 10

    Txt {
        width: parent.width
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
        color: Theme.fgDim
        text: "Switch a panel off to take it out of the menus, move it with the arrows. \"Own process\" panels give their memory back when closed; "
            + "in the tray they stay running instead and open at once."
    }

    Rectangle {
        width: root.width
        implicitHeight: list.implicitHeight
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim

        Column {
            id: list
            width: parent.width
            Repeater {
                model: Panels.ordered
                Item {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool isOff: Panels.off(modelData.key)
                    width: list.width
                    height: 46
                    Rectangle { visible: row.index > 0; width: parent.width - 24; x: 12; height: 1; color: Theme.lineDim }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12; anchors.rightMargin: 10
                        spacing: 8
                        Column {
                            Layout.fillWidth: true
                            opacity: row.isOff ? 0.45 : 1
                            Row {
                                spacing: 8
                                Txt { text: row.modelData.label; font.bold: true }
                                Txt {
                                    visible: text !== ""
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: row.modelData.external ? "own program" : row.modelData.hosted ? (Panels.background[row.modelData.key] ? "own process · in the tray now" : "own process") : ""
                                    color: Theme.fgFaint; font.pixelSize: Theme.fontSmall
                                }
                            }
                            Txt { width: parent.width; elide: Text.ElideRight; text: row.modelData.desc; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                        }
                        Btn {
                            visible: !!row.modelData.hosted
                            enabled: !row.isOff
                            label: "TRAY"; fontSize: 10
                            active: Panels.tray(row.modelData.key)
                            onClicked: Panels.setTray(row.modelData.key, !Panels.tray(row.modelData.key))
                        }
                        Btn { label: "▲"; fontSize: 10; flat: true; enabled: row.index > 0; onClicked: Panels.move(row.modelData.key, -1) }
                        Btn { label: "▼"; fontSize: 10; flat: true; enabled: row.index < Panels.ordered.length - 1; onClicked: Panels.move(row.modelData.key, 1) }
                        Btn {
                            enabled: row.modelData.key !== "cfg"
                            label: row.modelData.key === "cfg" ? "ALWAYS" : row.isOff ? "OFF" : "ON"; fontSize: 10
                            active: !row.isOff
                            onClicked: Panels.setOff(row.modelData.key, !row.isOff)
                        }
                    }
                }
            }
        }
    }
}
