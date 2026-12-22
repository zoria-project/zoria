// ShadowRings.qml — a soft shadow or glow drawn only OUTSIDE a rounded rectangle: concentric one-step rings whose alpha falls
// off with distance. A blurred shadow rectangle would also colour the inside of a translucent glass surface; this does not.
// Put it as a child of the box with a negative z. `dy` lowers the whole shadow; `blur` is its reach in pixels.
// The rings are made by hand, and only once the shadow is seen: a Repeater here made fourteen of them for every box of every
// preset, seen or not, and Qt 6.12 fell in its list of them while a session started (2026-12-22, ROADMAP 227).
import QtQuick

Item {
    id: root
    property int radius: 0
    property int blur: 16
    property int dy: 0
    property color color: "#40000000"
    property int step: 2
    readonly property int count: Math.max(0, Math.floor(blur / step))
    property var rings: []
    property bool made: false
    anchors.fill: parent
    function fit() {
        if (!made || !visible) return
        while (rings.length > count) rings.pop().destroy()
        while (rings.length < count) rings.push(ring.createObject(root, { index: rings.length }))
    }
    onCountChanged: fit()
    onVisibleChanged: fit()
    Component.onCompleted: { made = true; fit() }
    Component {
        id: ring
        Rectangle {
            required property int index
            readonly property int d: (index + 1) * root.step
            readonly property real fall: 1 - (index / Math.max(1, root.count))
            x: -d; y: -d + root.dy
            width: root.width + 2 * d; height: root.height + 2 * d
            radius: root.radius + d
            color: "transparent"
            border.width: root.step
            border.color: Qt.alpha(root.color, root.color.a * fall * fall * 0.55)
        }
    }
}
