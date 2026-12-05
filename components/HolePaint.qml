// HolePaint.qml — fills its area with a color except for `holes` (item coordinates).
import QtQuick
import "holes.js" as Holes

Item {
    id: root
    property color color: "black"
    property var holes: []

    Repeater {
        model: Holes.pieces(root.width, root.height, root.holes)
        Rectangle {
            required property var modelData
            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height
            color: root.color
        }
    }
}
