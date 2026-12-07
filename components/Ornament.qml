// Ornament.qml — bar clock ornaments: "sunburst" (MIDNIGHT's half fan of rays) or "wonderland" (LOOKING GLASS's
// pocket-watch dial arc, winding crown loop and floating card diamond). Drawn from lines; nothing copied.
import QtQuick
import qs.config

Item {
    id: root
    property string kind: "sunburst"
    property color gold: Theme.line
    property bool mirror: false       // flip horizontally (the ornament on the clock's right)
    implicitWidth: kind === "wonderland" ? 34 : 28
    implicitHeight: kind === "wonderland" ? 18 : 14

    onGoldChanged: canvas.requestPaint()
    onKindChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        transform: Scale { origin.x: width / 2; xScale: root.mirror ? -1 : 1 }
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.strokeStyle = root.gold
            ctx.fillStyle = root.gold
            ctx.lineWidth = 1
            if (root.kind === "wonderland") {
                // Pocket-watch bow, crown stem, half dial arc with Roman-tick marks, and a floating diamond pip
                const cy = height / 2
                const rx = width - 4
                ctx.beginPath()
                ctx.arc(rx, cy, 6.5, Math.PI * 0.58, Math.PI * 1.42)
                ctx.stroke()
                for (let k = -2; k <= 2; k++) {
                    const a = Math.PI + k * 0.34
                    ctx.beginPath()
                    ctx.moveTo(rx + Math.cos(a) * 4.5, cy + Math.sin(a) * 4.5)
                    ctx.lineTo(rx + Math.cos(a) * 6.5, cy + Math.sin(a) * 6.5)
                    ctx.stroke()
                }
                // Winding stem + bow ring extending outward
                ctx.beginPath()
                ctx.moveTo(rx - 6.5, cy)
                ctx.lineTo(rx - 10.5, cy)
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(rx - 13, cy, 2.5, 0, Math.PI * 2)
                ctx.stroke()
                // Floating surreal card diamond pip on the outer wing
                const dx = 5, dy = cy
                ctx.beginPath()
                ctx.moveTo(dx, dy - 3.5)
                ctx.lineTo(dx + 3, dy)
                ctx.lineTo(dx, dy + 3.5)
                ctx.lineTo(dx - 3, dy)
                ctx.closePath()
                ctx.fill()
                return
            }
            const cx = width / 2, cy = height - 1
            ctx.beginPath(); ctx.moveTo(1, cy); ctx.lineTo(width - 1, cy)
            for (let i = 0; i <= 6; ++i) {
                const a = Math.PI + i * Math.PI / 6
                ctx.moveTo(cx + Math.cos(a) * 3, cy + Math.sin(a) * 3)
                ctx.lineTo(cx + Math.cos(a) * (height - 2), cy + Math.sin(a) * (height - 2))
            }
            ctx.stroke()
        }
        Component.onCompleted: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }
}
