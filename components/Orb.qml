// Orb.qml — round glossy start button, drawn from shapes (no artwork). Sized from its own height.
import QtQuick
import qs.config

Item {
    id: root
    property color body: "#1e73d8"
    property color light: "#6fb8ff"
    property bool hot: false           // pressed or open
    readonly property bool hovered: mouse.containsMouse
    property alias emblem: emblemSlot.data
    signal clicked()
    implicitWidth: 54
    implicitHeight: 54

    Rectangle {                                    // soft outer glow
        anchors.centerIn: parent
        width: parent.width + 6; height: width; radius: width / 2
        color: Qt.alpha(Config.aeroGlowTint, root.hovered || root.hot ? 0.45 : 0.18)
        Behavior on color { ColorAnimation { duration: 150 } }
    }
    Rectangle {                                    // body
        anchors.fill: parent; radius: width / 2
        border.width: 1; border.color: "#cc0e2f55"
        gradient: Gradient {
            GradientStop { position: 0; color: root.light }
            GradientStop { position: 0.55; color: root.body }
            GradientStop { position: 1; color: Qt.darker(root.body, 1.5) }
        }
    }
    Rectangle {                                    // top gloss crescent
        x: parent.width * 0.12; y: parent.height * 0.05
        width: parent.width * 0.76; height: parent.height * 0.48; radius: height / 2
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha("white", 0.75) }
            GradientStop { position: 1; color: Qt.alpha("white", 0.05) }
        }
    }
    Item { id: emblemSlot; anchors.centerIn: parent; width: parent.width * 0.5; height: width }
    Rectangle {                                    // faint specular sweep on hover
        visible: root.hovered
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width * 0.35; height: parent.height * 0.9
        x: parent.width * 0.3
        rotation: 20; opacity: 0.35
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: "transparent" }
            GradientStop { position: 0.5; color: "white" }
            GradientStop { position: 1; color: "transparent" }
        }
    }
    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; onClicked: root.clicked() }
}
