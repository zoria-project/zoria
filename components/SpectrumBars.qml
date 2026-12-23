// SpectrumBars.qml — aggressive mirrored spectrum: bars grow up and down from a
// center line, falling peak ticks, bass-driven jitter and scanline glitches.
import QtQuick
import qs.config
import qs.services

Canvas {
    id: root
    implicitWidth: 0
    implicitHeight: 0
    clip: true
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    property int bars: 48            // resampled bar count
    property real gain: 1.25
    property string style: Config.visualizerStyle
    property bool mirror: style === "mirror"
    property bool glitch: true
    property color barColor: Theme.fg
    renderStrategy: Canvas.Cooperative

    Connections {
        target: Cava
        function onFrameChanged() { root.requestPaint() }
    }

    function sample(arr, i, n) {
        if (!arr || arr.length === 0) return 0
        const pos = i / Math.max(1, n - 1) * (arr.length - 1)
        const lo = Math.floor(pos), hi = Math.min(arr.length - 1, lo + 1)
        return arr[lo] + (arr[hi] - arr[lo]) * (pos - lo)
    }

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const v = Cava.values
        if (!v || v.length === 0) return

        const n = Math.max(1, Math.min(bars, Math.floor(width / 3)))
        const gap = n > 1 ? Math.min(2, width / n / 2) : 0
        const bw = Math.max(1, (width - gap * (n - 1)) / n)
        const mid = mirror ? height / 2 : height
        const half = mirror ? height / 2 : height
        const jitter = glitch && Cava.hit ? (Math.random() - 0.5) * 6 : 0

        if (style === "wave") {
            ctx.strokeStyle = Theme.accent
            ctx.lineWidth = Math.max(1.5, height / 35)
            ctx.globalAlpha = 0.9
            ctx.beginPath()
            for (let i = 0; i < n; i++) {
                const val = Math.min(1, sample(v, i, n) * gain)
                const x = i / Math.max(1, n - 1) * width
                const y = height / 2 - val * height * 0.42 * (i % 2 ? 1 : -1)
                if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y)
            }
            ctx.stroke()
            ctx.globalAlpha = 0.22 + Cava.energy * 0.3
            ctx.fillStyle = Theme.line
            ctx.fillRect(0, height / 2, width, 1)
            return
        }

        if (style === "dots") {
            ctx.fillStyle = Theme.accent
            for (let i = 0; i < n; i++) {
                const val = Math.min(1, sample(v, i, n) * gain)
                const x = (i + 0.5) / n * width
                const y = height - 3 - val * (height - 6)
                const r = 1.5 + val * Math.min(5, height / 7)
                ctx.globalAlpha = 0.35 + val * 0.65
                ctx.beginPath(); ctx.arc(x, y, r, 0, Math.PI * 2); ctx.fill()
            }
            return
        }

        ctx.fillStyle = style === "radial" ? Theme.accent : root.barColor
        for (let i = 0; i < n; i++) {
            const val = Math.min(1, Math.pow(sample(v, i, n) * gain, 0.85))
            const h = Math.max(1, val * (half - 2))
            const x = i * (bw + gap) + (i % 2 ? jitter : -jitter)
            ctx.globalAlpha = 0.55 + val * 0.45
            if (mirror) {
                ctx.fillRect(x, mid - h, bw, h)
                ctx.globalAlpha *= 0.45
                ctx.fillRect(x, mid + 1, bw, h * 0.7)
            } else {
                ctx.fillRect(x, mid - h, bw, h)
            }
            // peak tick
            const pk = Math.min(1, sample(Cava.peaks, i, n) * gain)
            ctx.globalAlpha = 1
            ctx.fillStyle = pk > 0.97 ? Theme.critical : root.barColor
            ctx.fillRect(x, mid - pk * (half - 2) - 2, bw, 2)
            ctx.fillStyle = style === "radial" ? Theme.accent : root.barColor
        }

        // center line
        if (mirror) {
            ctx.globalAlpha = 0.35
            ctx.fillRect(0, mid, width, 1)
        }

        // glitch scanlines on bass hits
        if (glitch && Cava.hit) {
            for (let s = 0; s < 3; s++) {
                ctx.globalAlpha = 0.25 + Math.random() * 0.4
                ctx.fillRect(0, Math.random() * height, width, 1 + Math.random() * 2)
            }
        }
        ctx.globalAlpha = 1
    }
}
