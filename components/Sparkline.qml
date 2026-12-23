// Sparkline.qml — tiny history graph (1 px line).
import QtQuick
import qs.config

Canvas {
    id: root
    property var values: []
    property real maxValue: 0   // 0 = scale to the history maximum
    property color lineColor: Theme.fg

    onValuesChanged: requestPaint()
    onLineColorChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const v = root.values
        if (!v || v.length < 2) return
        let max = root.maxValue
        if (max <= 0) { max = 1; for (let i = 0; i < v.length; i++) max = Math.max(max, v[i]) }
        const stepX = width / (v.length - 1)
        ctx.strokeStyle = root.lineColor
        ctx.lineWidth = 1
        ctx.beginPath()
        for (let i = 0; i < v.length; i++) {
            const x = i * stepX
            const y = height - 1 - (Math.max(0, Math.min(v[i], max)) / max) * (height - 2)
            if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y)
        }
        ctx.stroke()
    }
}
