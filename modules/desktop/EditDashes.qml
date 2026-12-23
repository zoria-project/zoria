// EditDashes.qml — a rectangle of dashes: what can be taken hold of, and an edge that is free (modules/desktop/EditGrab.qml).
import QtQuick
import QtQuick.Shapes
import qs.config

Shape {
    id: root
    property color ink: Theme.fgDim
    property real thick: 1
    ShapePath {
        strokeColor: root.ink; strokeWidth: root.thick; fillColor: "transparent"
        strokeStyle: ShapePath.DashLine; dashPattern: [4, 3]
        startX: 0.5; startY: 0.5
        PathLine { x: root.width - 0.5; y: 0.5 }
        PathLine { x: root.width - 0.5; y: root.height - 0.5 }
        PathLine { x: 0.5; y: root.height - 0.5 }
        PathLine { x: 0.5; y: 0.5 }
    }
}
