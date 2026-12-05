// LocketShard.qml — a key's shard (LOCKET, PRESETS D43): a crystal drawn from the key's fingerprint, so the same key
// always looks the same and two keys rarely alike. A picture to tell keys apart at a glance; the fingerprint below it
// is what to compare.
import QtQuick
import qs.config

Canvas {
    id: root
    property string fp: ""
    property color ink: Theme.fg
    property color facet: Theme.fgFaint
    implicitWidth: 40
    implicitHeight: 52

    // a number 0..1 from the fingerprint's i-th character pair
    function h(i) {
        const s = fp.replace(/^SHA256:/, "")
        if (s.length === 0) return 0.5
        const a = s.charCodeAt((i * 2) % s.length), b = s.charCodeAt((i * 2 + 1) % s.length)
        return ((a * 31 + b * 17 + i * 13) % 97) / 96
    }
    onFpChanged: requestPaint()
    onInkChanged: requestPaint()
    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const w = width, ht = height, cx = w / 2
        const tip = { x: cx + (h(0) - 0.5) * w * 0.3, y: 2 }
        const foot = { x: cx + (h(1) - 0.5) * w * 0.4, y: ht - 2 }
        const n = 2 + Math.round(h(2) * 2)                        // 2..4 points down each side
        const west = [], east = []
        for (let i = 0; i < n; i++) {
            const t = (i + 1) / (n + 1)
            west.push({ x: 2 + h(3 + i) * w * 0.28, y: 2 + t * (ht - 4) + (h(9 + i) - 0.5) * 6 })
            east.push({ x: w - 2 - h(15 + i) * w * 0.28, y: 2 + t * (ht - 4) + (h(21 + i) - 0.5) * 6 })
        }
        const core = { x: cx + (h(27) - 0.5) * w * 0.3, y: ht * (0.35 + h(28) * 0.3) }
        ctx.lineJoin = "round"
        ctx.strokeStyle = root.facet
        ctx.lineWidth = 1
        ctx.beginPath()
        ctx.moveTo(tip.x, tip.y); ctx.lineTo(core.x, core.y); ctx.lineTo(foot.x, foot.y)
        ctx.moveTo(west[Math.floor(n / 2)].x, west[Math.floor(n / 2)].y); ctx.lineTo(core.x, core.y)
        ctx.lineTo(east[Math.floor((n - 1) / 2)].x, east[Math.floor((n - 1) / 2)].y)
        ctx.stroke()
        ctx.strokeStyle = root.ink
        ctx.lineWidth = 1.5
        ctx.beginPath()
        ctx.moveTo(tip.x, tip.y)
        for (const p of east) ctx.lineTo(p.x, p.y)
        ctx.lineTo(foot.x, foot.y)
        for (let i = west.length - 1; i >= 0; i--) ctx.lineTo(west[i].x, west[i].y)
        ctx.closePath()
        ctx.stroke()
    }
}
