// ArcanaFrame.qml — the inner hairline of a tarot card, its corners turned in (Config.arcana). Laid over a panel or a card.
import QtQuick
import QtQuick.Shapes
import qs.config

Shape {
    id: root
    property int inset: 5
    property int notch: 9
    property color line: Theme.alpha(Theme.amber, 0.3)
    anchors.fill: parent
    preferredRendererType: Shape.CurveRenderer
    readonly property real l: inset + 0.5
    readonly property real r: width - inset - 0.5
    readonly property real b: height - inset - 0.5
    ShapePath {
        strokeColor: root.line
        strokeWidth: 1
        fillColor: "transparent"
        startX: root.l + root.notch; startY: root.l
        PathLine { x: root.r - root.notch; y: root.l }
        PathArc { x: root.r; y: root.l + root.notch; radiusX: root.notch; radiusY: root.notch; direction: PathArc.Counterclockwise }
        PathLine { x: root.r; y: root.b - root.notch }
        PathArc { x: root.r - root.notch; y: root.b; radiusX: root.notch; radiusY: root.notch; direction: PathArc.Counterclockwise }
        PathLine { x: root.l + root.notch; y: root.b }
        PathArc { x: root.l; y: root.b - root.notch; radiusX: root.notch; radiusY: root.notch; direction: PathArc.Counterclockwise }
        PathLine { x: root.l; y: root.l + root.notch }
        PathArc { x: root.l + root.notch; y: root.l; radiusX: root.notch; radiusY: root.notch; direction: PathArc.Counterclockwise }
    }
}
