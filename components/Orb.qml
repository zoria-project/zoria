// Orb.qml — the glossy start button. Round and drawn from shapes, with an emblem in it; or, given a picture, that
// picture as the whole button (SKY GLASS: the user's glass tile with the hare, 2026-12-10). Sized from its own height.
import QtQuick
import qs.config

Item {
    id: root
    property color body: "#1e73d8"
    property color light: "#6fb8ff"
    property bool hot: false           // pressed or open
    readonly property bool hovered: mouse.containsMouse
    property alias emblem: emblemSlot.data
    property string picture: ""        // a picture that is the whole button (its own shape and gloss)
    readonly property bool pictured: picture !== ""
    signal clicked()
    implicitWidth: 54
    implicitHeight: 54

    Rectangle {                                    // soft outer glow
        anchors.centerIn: parent
        width: parent.width + 6; height: width; radius: root.pictured ? width * 0.24 : width / 2
        color: Qt.alpha(Config.aeroGlowTint, root.hovered || root.hot ? 0.45 : root.pictured ? 0 : 0.18)
        Behavior on color { ColorAnimation { duration: 150 } }
    }
    Image {                                        // the picture, as the button
        visible: root.pictured
        anchors.fill: parent
        source: root.picture
        sourceSize.width: width * 2; sourceSize.height: height * 2
        smooth: true; mipmap: true
        opacity: root.hot ? 0.82 : 1
        scale: mouse.pressed ? 0.95 : 1
        Behavior on scale { NumberAnimation { duration: 80 } }
    }
    Rectangle {                                    // body
        visible: !root.pictured
        anchors.fill: parent; radius: width / 2
        border.width: 1; border.color: "#cc0e2f55"
        gradient: Gradient {
            GradientStop { position: 0; color: root.light }
            GradientStop { position: 0.55; color: root.body }
            GradientStop { position: 1; color: Qt.darker(root.body, 1.5) }
        }
    }
    Rectangle {                                    // top gloss crescent
        visible: !root.pictured
        x: parent.width * 0.12; y: parent.height * 0.05
        width: parent.width * 0.76; height: parent.height * 0.48; radius: height / 2
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha("white", 0.75) }
            GradientStop { position: 1; color: Qt.alpha("white", 0.05) }
        }
    }
    Item { id: emblemSlot; visible: !root.pictured; anchors.centerIn: parent; width: parent.width * 0.5; height: width }
    Rectangle {                                    // faint specular sweep on hover
        visible: root.hovered && !root.pictured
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
