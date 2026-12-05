// ShadowRings.qml — a soft shadow or glow drawn only OUTSIDE a rounded rectangle: concentric one-step rings whose alpha falls
// off with distance. A blurred shadow rectangle would also colour the inside of a translucent glass surface; this does not.
// Put it as a child of the box with a negative z. `dy` lowers the whole shadow; `blur` is its reach in pixels.
import QtQuick

Item {
    id: root
    property int radius: 0
    property int blur: 16
    property int dy: 0
    property color color: "#40000000"
    property int step: 2
    anchors.fill: parent
    Repeater {
        model: Math.max(0, Math.floor(root.blur / root.step))
        Rectangle {
            required property int index
            readonly property int d: (index + 1) * root.step
            readonly property real fall: 1 - (index / Math.max(1, Math.floor(root.blur / root.step)))
            x: -d; y: -d + root.dy
            width: root.width + 2 * d; height: root.height + 2 * d
            radius: root.radius + d
            color: "transparent"
            border.width: root.step
            border.color: Qt.alpha(root.color, root.color.a * fall * fall * 0.55)
        }
    }
}
