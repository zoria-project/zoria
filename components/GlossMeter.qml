// GlossMeter.qml — the smooth progress/volume bar: inset track, glossy fill in the preset's colour (Theme.meterInk).
import QtQuick
import qs.config

Item {
    id: root
    property real value: 0
    property color fill: Theme.meterInk
    readonly property bool sky: Theme.aeroBar && !Theme.lightInk       // the glass taskbars' cool groove
    readonly property real v: isFinite(value) ? Math.max(0, Math.min(1, value)) : 0
    implicitWidth: 120
    implicitHeight: 14

    Rectangle {                                    // inset track
        anchors.fill: parent; radius: height / 2
        color: Theme.meterGroove
        border.width: 1; border.color: root.sky ? "#8fa6c4" : Theme.line
        gradient: Gradient {
            GradientStop { position: 0; color: root.sky ? "#c9d5e3" : Qt.darker(Theme.meterGroove, 1.08) }
            GradientStop { position: 1; color: root.sky ? "#eef3f8" : Qt.lighter(Theme.meterGroove, 1.06) }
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
