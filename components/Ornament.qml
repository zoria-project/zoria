// Ornament.qml — bar clock ornaments: "sunburst" (MIDNIGHT's half fan of rays) or "wonderland" (LOOKING GLASS's
// pocket-watch medallion dial, tea-time watch hands, fob chain and card diamond filigree). Drawn from lines; nothing copied.
import QtQuick
import qs.config

Item {
    id: root
    property string kind: "sunburst"
    property color gold: Theme.line
    property bool mirror: false       // flip horizontally (the ornament on the clock's right)
    implicitWidth: kind === "wonderland" ? 42 : 28
    implicitHeight: kind === "wonderland" ? 20 : 14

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
            ctx.lineWidth = 1.15
            if (root.kind === "wonderland") {
                const cy = height / 2
                const rx = width - 8
                // Pocket-watch outer bezel & inner chapter ring
                ctx.beginPath()
                ctx.arc(rx, cy, 7.2, Math.PI * 0.35, Math.PI * 1.65)
                ctx.stroke()
                ctx.lineWidth = 0.8
                ctx.beginPath()
                ctx.arc(rx, cy, 5.2, Math.PI * 0.45, Math.PI * 1.55)
                ctx.stroke()
                // Dial ticks
                for (let k = -3; k <= 3; k++) {
                    const a = Math.PI + k * 0.32
                    ctx.beginPath()
                    ctx.moveTo(rx + Math.cos(a) * 5.0, cy + Math.sin(a) * 5.0)
                    ctx.lineTo(rx + Math.cos(a) * 7.2, cy + Math.sin(a) * 7.2)
                    ctx.stroke()
                }
                // Frozen tea-time hands (6 o'clock & 9 o'clock)
                ctx.lineWidth = 1.1
                ctx.beginPath()
                ctx.moveTo(rx, cy); ctx.lineTo(rx - 4.2, cy)
                ctx.moveTo(rx, cy); ctx.lineTo(rx, cy + 4.4)
                ctx.stroke()
                // Winding stem + bow ring + looped fob chain
                ctx.beginPath()
                ctx.moveTo(rx - 7.2, cy); ctx.lineTo(rx - 11.5, cy)
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(rx - 14.2, cy, 2.6, 0, Math.PI * 2)
                ctx.stroke()
                ctx.lineWidth = 0.85
                ctx.beginPath()
                ctx.moveTo(rx - 16.8, cy)
                ctx.quadraticCurveTo(rx - 21, cy + 4, 9, cy)
                ctx.stroke()
                // Floating card diamond pip on the outer wing
                const dx = 5, dy = cy
                ctx.beginPath()
                ctx.moveTo(dx, dy - 3.8); ctx.lineTo(dx + 3.2, dy); ctx.lineTo(dx, dy + 3.8); ctx.lineTo(dx - 3.2, dy)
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
