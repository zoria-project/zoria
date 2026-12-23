// ShutdownButton.qml — split button: "Shut down" (asks once more) and an arrow menu with the other actions.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.components

Item {
    id: root
    property bool menuOpen: false
    property bool armed: false
    // [{label, run}] shown in the arrow menu
    property var actions: []
    signal shutdown()
    implicitHeight: 26
    Layout.preferredHeight: 26

    // The button wears the menu it sits in: dark glass with white words on the glass menu's dark pane (the user,
    // 2026-12-10: closer to its model), raised keys on a bevelled look (KILN), the light gloss elsewhere.
    readonly property bool bevel: Config.surfaceStyle === "bevel"
    readonly property bool darkGlass: Config.surfaceStyle === "glass"
    readonly property color face: darkGlass ? "#24405c" : "#e6edf6"
    readonly property color words: darkGlass ? "#ffffff" : "#1e1e1e"
    function press() {
        if (armed) { armed = false; shutdown() }
        else { armed = true; menuOpen = false; disarm.restart() }
    }

    Timer { id: disarm; interval: 3000; onTriggered: root.armed = false }

    Row {
        id: split
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        height: 26
        spacing: 1
        visible: !root.bevel
        GlossButton {
            width: parent.width - arrow.width - 1
            height: parent.height
            base: root.face; ink: root.words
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
            base: root.face; ink: root.words
            text: root.menuOpen ? "▾" : "▸"
            onClicked: { root.menuOpen = !root.menuOpen; root.armed = false }
        }
    }
    Row {                                          // the same two, as raised keys
        visible: root.bevel
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        height: 26
        spacing: 2
        Btn { width: parent.width - 26; height: parent.height; label: root.armed ? "Again to shut down" : "Shut down"; danger: root.armed; onClicked: root.press() }
        Btn { width: 24; height: parent.height; label: root.menuOpen ? "▾" : "▸"; onClicked: { root.menuOpen = !root.menuOpen; root.armed = false } }
    }
    Rectangle {                                    // arrow menu, opens upward
        visible: root.menuOpen
        anchors.right: parent.right
        anchors.bottom: split.top; anchors.bottomMargin: 3
        width: Math.max(root.width, 120)
        height: menu.implicitHeight + 6
        radius: root.bevel ? 0 : 3
        color: root.bevel ? Theme.bgRaised : "#f4f8fc"
        border.width: 1; border.color: root.bevel ? Theme.line : "#8fa6c4"
        Column {
            id: menu
            x: 3; y: 3; width: parent.width - 6
            Repeater {
                model: root.actions
                Rectangle {
                    required property var modelData
                    width: menu.width; height: 24; radius: 2
                    color: itemMouse.containsMouse ? (root.bevel ? Theme.alpha(Theme.fg, 0.14) : "#cde8ff") : "transparent"
                    border.width: itemMouse.containsMouse ? 1 : 0; border.color: "#7da2ce"
                    Text { anchors.verticalCenter: parent.verticalCenter; x: 8; textFormat: Text.PlainText; text: modelData.label; color: root.bevel ? Theme.fg : "#1e1e1e"; font.family: Theme.font; font.pixelSize: Theme.fontNormal }
                    MouseArea { id: itemMouse; anchors.fill: parent; hoverEnabled: true; onClicked: { root.menuOpen = false; modelData.run() } }
                }
            }
        }
    }
}
