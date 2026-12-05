// Ornament.qml — the sunburst: a half fan of rays over a small base, flanking the bar's centred clock (MIDNIGHT,
// Config.barCenterClock + barClockOrnaments). Drawn from lines; nothing copied.
import QtQuick
import qs.config

Item {
    id: root
    property string kind: "sunburst"  // the one kind left
    property color gold: Theme.line
    property bool mirror: false       // flip horizontally (the fan on the clock's right)
    implicitWidth: 28
    implicitHeight: 14

    Canvas {
        anchors.fill: parent
        transform: Scale { origin.x: width / 2; xScale: root.mirror ? -1 : 1 }
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.strokeStyle = root.gold; ctx.lineWidth = 1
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
    }
}
