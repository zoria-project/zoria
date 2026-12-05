// SpectrumRing.qml — sci-fi radial analyser HUD.
//   * mirrored radial bars around a core that swells with the bass
//   * falling peak markers, red only when clipping
//   * two counter-rotating tick rings whose speed follows the energy
//   * segmented arc gauges (bass / energy), "SIGNAL" readouts
//   * on bass transients: ghost offset ring, radial shards and scanline glitches
import QtQuick
import qs.config
import qs.services

Canvas {
    id: root
    property real spin: 0
    renderStrategy: Canvas.Cooperative

    Connections {
        target: Cava
        function onFrameChanged() {
            root.spin += 0.004 + Cava.energy * 0.05
            root.requestPaint()
        }
    }

    function arc(ctx, cx, cy, r, a0, a1, w) {
        ctx.lineWidth = w
        ctx.beginPath()
        ctx.arc(cx, cy, r, a0, a1, false)
        ctx.stroke()
    }

    function drawBars(ctx, cx, cy, r0, len, v, pk, offset) {
        const n = v.length
        for (let side = 0; side < 2; side++) {
            for (let i = 0; i < n; i++) {
                const t = (i + 0.5) / n
                const a = -Math.PI / 2 + (side === 0 ? 1 : -1) * t * Math.PI
                const val = Math.min(1, Math.pow(v[i] * 1.3, 0.8))
                const l = 2 + val * len
                const ca = Math.cos(a), sa = Math.sin(a)
                ctx.globalAlpha = 0.35 + val * 0.65
                ctx.lineWidth = 3
                ctx.beginPath()
                ctx.moveTo(cx + ca * r0 + offset, cy + sa * r0)
                ctx.lineTo(cx + ca * (r0 + l) + offset, cy + sa * (r0 + l))
                ctx.stroke()
                if (pk) {
                    const p = Math.min(1, pk[i] * 1.3)
                    const rp = r0 + 4 + p * len
                    ctx.globalAlpha = 1
                    ctx.fillStyle = p > 0.97 ? Theme.critical : Theme.fg
                    ctx.fillRect(cx + ca * rp - 1.5 + offset, cy + sa * rp - 1.5, 3, 3)
                }
            }
        }
    }

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const v = Cava.values
        if (!v || v.length === 0) return

        const cx = width / 2, cy = height / 2
        const R = Math.min(width, height) / 2
        const bass = Cava.bass, energy = Cava.energy
        const core = R * 0.26 * (1 + bass * 0.35)
        const len = R * 0.42
        ctx.strokeStyle = Theme.fg
        ctx.fillStyle = Theme.fg

        // --- core
        ctx.globalAlpha = 0.08 + bass * 0.35
        ctx.beginPath(); ctx.arc(cx, cy, core, 0, Math.PI * 2); ctx.fill()
        ctx.globalAlpha = 0.9
        arc(ctx, cx, cy, core, 0, Math.PI * 2, 2)
        ctx.globalAlpha = 0.4
        arc(ctx, cx, cy, core * 0.72, 0, Math.PI * 2, 1)

        // --- ghost ring on transients
        if (Cava.hit) {
            ctx.strokeStyle = Theme.fg
            drawBars(ctx, cx, cy, core + 6, len, v, null, (Math.random() - 0.5) * 18)
        }

        // --- main radial bars + peaks
        ctx.strokeStyle = Theme.fg
        drawBars(ctx, cx, cy, core + 6, len, v, Cava.peaks, 0)

        // --- rotating tick ring (outer)
        const rt = core + len + R * 0.1
        ctx.globalAlpha = 0.7
        for (let k = 0; k < 120; k++) {
            const a = root.spin + k / 120 * Math.PI * 2
            const long = k % 10 === 0
            const l = long ? 10 : 4
            ctx.lineWidth = long ? 2 : 1
            ctx.beginPath()
            ctx.moveTo(cx + Math.cos(a) * rt, cy + Math.sin(a) * rt)
            ctx.lineTo(cx + Math.cos(a) * (rt + l), cy + Math.sin(a) * (rt + l))
            ctx.stroke()
        }

        // --- counter-rotating dashed arcs (inner)
        const rd = core + len + R * 0.04
        ctx.globalAlpha = 0.45
        for (let k = 0; k < 8; k++) {
            const a = -root.spin * 1.7 + k / 8 * Math.PI * 2
            arc(ctx, cx, cy, rd, a, a + Math.PI / 8 * (0.5 + energy), 1)
        }

        // --- segmented gauges: bass (left), energy (right)
        const rg = rt + R * 0.1
        const segs = 18
        for (let s = 0; s < segs; s++) {
            const on = s / segs
            const a0 = Math.PI * 0.62 + s / segs * Math.PI * 0.5
            ctx.globalAlpha = on < bass ? 0.95 : 0.15
            arc(ctx, cx, cy, rg, a0, a0 + Math.PI * 0.5 / segs * 0.7, 5)
            const b0 = Math.PI * 0.38 - (s + 1) / segs * Math.PI * 0.5
            ctx.globalAlpha = on < energy * 1.6 ? 0.95 : 0.15
            arc(ctx, cx, cy, rg, b0 + Math.PI * 0.5 / segs * 0.3, b0 + Math.PI * 0.5 / segs, 5)
        }

        // --- radial shards + scanlines on transients
        if (Cava.hit) {
            ctx.globalAlpha = 0.8
            for (let s = 0; s < 6; s++) {
                const a = Math.random() * Math.PI * 2
                const r1 = rt + 14 + Math.random() * 20
                ctx.lineWidth = 2
                ctx.beginPath()
                ctx.moveTo(cx + Math.cos(a) * r1, cy + Math.sin(a) * r1)
                ctx.lineTo(cx + Math.cos(a) * (r1 + 10 + Math.random() * 30), cy + Math.sin(a) * (r1 + 10 + Math.random() * 30))
                ctx.stroke()
            }
            for (let s = 0; s < 4; s++) {
                ctx.globalAlpha = 0.15 + Math.random() * 0.35
                ctx.fillRect(Math.random() * width * 0.3, Math.random() * height, width * (0.4 + Math.random() * 0.6), 1 + Math.random() * 2)
            }
        }
        ctx.globalAlpha = 1
    }
}
