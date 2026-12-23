// AlertCard.qml — one critical warning pinned on top of the notification stack (services/Alerts.qml): it stays until
// ACKNOWLEDGE. The preset's own card (Box), with the critical colour for its edge and its tag.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Box {
    id: root
    required property var alert
    readonly property bool done: !!Alerts.acknowledged[alert.key]
    brackets: Config.notificationStyle === "hud"
    color: Theme.glassOverlay
    border.color: Theme.critical
    implicitHeight: layout.implicitHeight + 2 * Theme.pad

    Rectangle {                                    // the red edge: what makes it a warning, whatever the preset draws
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: 3
        color: Theme.critical
        opacity: root.done ? 0.45 : 1
    }

    ColumnLayout {
        id: layout
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.pad; leftMargin: Theme.pad + 4 }
        spacing: 4
        RowLayout {
            spacing: 6
            Txt {
                visible: Config.barLabelStyle !== "text"
                text: Theme.g(0xF0026)
                color: Theme.critical
                font.pixelSize: Theme.fontSmall + 2
            }
            Txt {
                text: root.done ? "ACKNOWLEDGED" : "CRITICAL"
                color: Theme.critical
                font.pixelSize: Theme.fontSmall
                font.bold: true
            }
        }
        Txt {
            Layout.fillWidth: true
            text: root.alert.title
            font.bold: true
            wrapMode: Text.Wrap
        }
        Txt {
            Layout.fillWidth: true
            text: root.alert.text
            color: Theme.fgDim
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.topMargin: 4
            spacing: Theme.gap
            Btn {
                visible: !root.done
                label: "ACKNOWLEDGE"
                danger: true
                onClicked: Alerts.acknowledge(root.alert.key)
            }
            Btn {
                visible: root.alert.action === "admin"
                label: "DETAILS"
                onClicked: { Alerts.acknowledge(root.alert.key); Sysadmin.open("") }
            }
            Btn {                                  // an acknowledged one shows only in the opened list: it closes the list
                visible: root.done
                label: "HIDE"
                onClicked: Alerts.panelOpen = false
            }
        }
    }

    // a right click puts it away: acknowledged if it was waiting, the opened list closed if it was already acknowledged
    // (its cause still holds, so it stays calmer in the bar's module)
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: { if (root.done) Alerts.panelOpen = false; else Alerts.acknowledge(root.alert.key) }
    }
}
