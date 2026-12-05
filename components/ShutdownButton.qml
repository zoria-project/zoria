// ShutdownButton.qml — split button: "Shut down" (asks once more) and an arrow menu with the other actions.
import QtQuick
import QtQuick.Layouts
import qs.config

Item {
    id: root
    property bool menuOpen: false
    property bool armed: false
    // [{label, run}] shown in the arrow menu
    property var actions: []
    signal shutdown()
    implicitHeight: 26
    Layout.preferredHeight: 26

    Timer { id: disarm; interval: 3000; onTriggered: root.armed = false }

    Row {
        id: split
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        height: 26
        spacing: 1
        GlossButton {
            width: parent.width - arrow.width - 1
            height: parent.height
            text: root.armed ? "Click again to shut down" : "Shut down"
            danger: root.armed
            onClicked: {
                if (root.armed) { root.armed = false; root.shutdown() }
                else { root.armed = true; root.menuOpen = false; disarm.restart() }
            }
        }
        GlossButton {
            id: arrow
            width: 24
            height: parent.height
            text: root.menuOpen ? "▾" : "▸"
            onClicked: { root.menuOpen = !root.menuOpen; root.armed = false }
        }
    }
    Rectangle {                                    // arrow menu, opens upward
        visible: root.menuOpen
        anchors.right: parent.right
        anchors.bottom: split.top; anchors.bottomMargin: 3
        width: Math.max(root.width, 120)
        height: menu.implicitHeight + 6
        radius: 3
        color: "#f4f8fc"
        border.width: 1; border.color: "#8fa6c4"
        Column {
            id: menu
            x: 3; y: 3; width: parent.width - 6
            Repeater {
                model: root.actions
                Rectangle {
                    required property var modelData
                    width: menu.width; height: 24; radius: 2
                    color: itemMouse.containsMouse ? "#cde8ff" : "transparent"
                    border.width: itemMouse.containsMouse ? 1 : 0; border.color: "#7da2ce"
                    Text { anchors.verticalCenter: parent.verticalCenter; x: 8; text: modelData.label; color: "#1e1e1e"; font.family: Theme.font; font.pixelSize: Theme.fontNormal }
                    MouseArea { id: itemMouse; anchors.fill: parent; hoverEnabled: true; onClicked: { root.menuOpen = false; modelData.run() } }
                }
            }
        }
    }
}
