// StrataHatch.qml — a hatched bar in STRATA (StrataDay.qml): what several small applications share, told from a colour
// by its stripes as well as its grey.
import QtQuick
import qs.config

Canvas {
    property color ink: Theme.fgDim
    onInkChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onPaint: {
        const g = getContext("2d")
        g.reset()
        g.fillStyle = Theme.alpha(ink, 0.35); g.fillRect(0, 0, width, height)
        g.strokeStyle = Theme.alpha(ink, 0.9); g.lineWidth = 1.5
        for (let x = -height; x < width; x += 5) { g.beginPath(); g.moveTo(x, height); g.lineTo(x + height, 0); g.stroke() }
    }
}
