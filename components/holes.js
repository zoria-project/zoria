// holes.js — split a w×h area into rectangles that cover everything except `holes`.
.pragma library

function pieces(w, h, holes) {
    const hs = (holes || []).filter(r => r && r.width > 0 && r.height > 0)
        .map(r => ({ x1: Math.max(0, r.x), y1: Math.max(0, r.y), x2: Math.min(w, r.x + r.width), y2: Math.min(h, r.y + r.height) }))
        .filter(r => r.x2 > r.x1 && r.y2 > r.y1)
    if (hs.length === 0) return [{ x: 0, y: 0, width: w, height: h }]
    const ys = [0, h]
    for (const r of hs) ys.push(r.y1, r.y2)
    const ey = Array.from(new Set(ys)).sort((a, b) => a - b)
    const out = []
    for (let i = 0; i + 1 < ey.length; i++) {
        const top = ey[i], bot = ey[i + 1]
        if (bot <= top) continue
        const cuts = hs.filter(r => r.y1 < bot && r.y2 > top).map(r => [r.x1, r.x2]).sort((a, b) => a[0] - b[0])
        let x = 0
        for (const c of cuts) {
            if (c[0] > x) out.push({ x: x, y: top, width: c[0] - x, height: bot - top })
            x = Math.max(x, c[1])
        }
        if (x < w) out.push({ x: x, y: top, width: w - x, height: bot - top })
    }
    return out
}
