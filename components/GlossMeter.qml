// GlossMeter.qml — the smooth green progress/volume bar: inset track, glossy green fill.
import QtQuick
import qs.config

Item {
    id: root
    property real value: 0
    property color fill: "#2ec46b"
    readonly property real v: isFinite(value) ? Math.max(0, Math.min(1, value)) : 0
    implicitWidth: 120
    implicitHeight: 14

    Rectangle {                                    // inset track
        anchors.fill: parent; radius: height / 2
        color: "#dfe7f0"
        border.width: 1; border.color: "#8fa6c4"
        gradient: Gradient {
            GradientStop { position: 0; color: "#c9d5e3" }
            GradientStop { position: 1; color: "#eef3f8" }
        }
    }
    Rectangle {
        x: 1; y: 1
        width: Math.max(height, (parent.width - 2) * root.v)
        height: parent.height - 2
        radius: height / 2
        visible: root.v > 0
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.lighter(root.fill, 1.35) }
            GradientStop { position: 0.5; color: root.fill }
            GradientStop { position: 0.51; color: Qt.darker(root.fill, 1.12) }
            GradientStop { position: 1; color: Qt.lighter(root.fill, 1.1) }
        }
        Behavior on width { NumberAnimation { duration: 120 } }
        Rectangle {                                // gloss on the top half
            x: 2; y: 1; width: parent.width - 4; height: parent.height / 2 - 1; radius: height / 2
            color: Qt.alpha("white", 0.35)
        }
    }
}
