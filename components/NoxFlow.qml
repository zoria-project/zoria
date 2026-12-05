// NoxFlow.qml — the flow of NOX's work (PRESETS D40): what its prompt is made of, as ribbons from their sources (the
// system prompt, the desktop, your words, what you sent along, the files and tools it read, its own earlier answers)
// into the model, and out of it into what it wrote (the answer, its reasoning, its tool calls). Over the model: what
// it read and how long that took; under it: what it wrote. Reading and writing apart, because on a local model reading
// a long prompt is most of the wait.
import QtQuick
import qs.config
import qs.services

Item {
    id: root
    clip: true

    // the sources, largest first; past six the rest are one ribbon
    readonly property var sources: {
        const l = Nox.context.filter(c => c.tokens > 0).slice().sort((a, b) => b.tokens - a.tokens)
        if (l.length <= 6) return l
        const rest = l.slice(5).reduce((s, c) => s + c.tokens, 0)
        return l.slice(0, 5).concat([{ source: "other", tokens: rest }])
    }
    readonly property var outs: {
        const o = Nox.outputs
        return [{ name: "answer", v: o.content }, { name: "reasoning", v: o.reasoning }, { name: "tool calls", v: o.tools }].filter(x => x.v > 0)
    }
    function name(src) {
        const s = String(src)
        return s.startsWith("attach:") ? s.slice(7) : s.startsWith("file:") ? s.slice(5).split("/").pop() : s.startsWith("tool:") ? s.slice(5) + " (tool)" : s
    }
    function sourceColor(src) {
        const s = String(src)
        return s === "user" ? Theme.accent : s === "desktop" ? Theme.amber : s.startsWith("attach:") ? Theme.accent
             : s === "system" || s === "assistant" || s === "other" ? Theme.fgFaint : Theme.fgDim
    }
    function outColor(n) { return n === "answer" ? Theme.fg : n === "tool calls" ? Theme.accent : Theme.fgFaint }
    function css(c, a) { return "rgba(" + Math.round(c.r * 255) + "," + Math.round(c.g * 255) + "," + Math.round(c.b * 255) + "," + a + ")" }
    function k(n) { return n >= 1000 ? (n / 1000).toFixed(n >= 10000 ? 0 : 1) + "k" : String(n) }
    function secs(ms) { return ms >= 60000 ? Math.round(ms / 60000) + " min" : (ms / 1000).toFixed(ms >= 10000 ? 0 : 1) + " s" }

    readonly property int labelW: Math.min(110, width * 0.28)
    readonly property real bandTop: 22
    readonly property real bandBottom: height - 22
    readonly property real modelX: width * 0.5 - 6
    readonly property var layout: {
        const tot = sources.reduce((s, c) => s + c.tokens, 0)
        const avail = Math.max(10, bandBottom - bandTop - 6 * Math.max(0, sources.length - 1))
        let y = bandTop
        const left = sources.map(c => { const h = Math.max(2, avail * c.tokens / Math.max(1, tot)); const r = { y: y, h: h, c: c }; y += h + 6; return r })
        const otot = outs.reduce((s, o) => s + o.v, 0)
        const oavail = Math.max(10, (bandBottom - bandTop) * 0.6 - 8 * Math.max(0, outs.length - 1))
        let oy = bandTop + (bandBottom - bandTop) * 0.2
        const right = outs.map(o => { const h = Math.max(2, oavail * o.v / Math.max(1, otot)); const r = { y: oy, h: h, o: o }; oy += h + 8; return r })
        // the labels at their ribbons, but never on top of each other: pushed down, then back up from the bottom
        const lineH = Theme.fontSmall + 3
        let prev = -1e9
        for (const r of left) { r.ly = Math.max(r.y + r.h / 2 - lineH / 2, prev + lineH); prev = r.ly }
        let next = height - lineH
        for (let i = left.length - 1; i >= 0; i--) { left[i].ly = Math.min(left[i].ly, next); next = left[i].ly - lineH }
        prev = -1e9
        for (const r of right) { r.ly = Math.max(r.y + r.h / 2 - lineH / 2, prev + lineH); prev = r.ly }
        return { left: left, right: right, tot: tot }
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const L = root.layout
            if (L.left.length === 0 && L.right.length === 0) return
            const x0 = root.labelW + 6, mx = root.modelX, mw = 12, x2 = root.width - root.labelW - 6
            const mTop = root.bandTop, mH = root.bandBottom - root.bandTop
            // into the model: each source's ribbon lands on its share of the model's height
            let my = mTop
            for (const r of L.left) {
                const h = mH * r.c.tokens / Math.max(1, L.tot)
                ctx.fillStyle = root.css(root.sourceColor(r.c.source), 0.32)
                ctx.beginPath()
                ctx.moveTo(x0, r.y)
                ctx.bezierCurveTo((x0 + mx) / 2, r.y, (x0 + mx) / 2, my, mx, my)
                ctx.lineTo(mx, my + h)
                ctx.bezierCurveTo((x0 + mx) / 2, my + h, (x0 + mx) / 2, r.y + r.h, x0, r.y + r.h)
                ctx.closePath(); ctx.fill()
                ctx.fillStyle = root.css(root.sourceColor(r.c.source), 0.9)
                ctx.fillRect(x0 - 4, r.y, 4, r.h)
                my += h
            }
            ctx.fillStyle = root.css(Theme.line, 1)
            ctx.fillRect(mx, mTop, mw, mH)
            // out of the model: what it wrote
            const oTot = L.right.reduce((s, r) => s + r.h, 0)
            let oy = mTop + (mH - oTot) / 2
            for (const r of L.right) {
                ctx.fillStyle = root.css(root.outColor(r.o.name), 0.4)
                ctx.beginPath()
                ctx.moveTo(mx + mw, oy)
                ctx.bezierCurveTo((mx + mw + x2) / 2, oy, (mx + mw + x2) / 2, r.y, x2, r.y)
                ctx.lineTo(x2, r.y + r.h)
                ctx.bezierCurveTo((mx + mw + x2) / 2, r.y + r.h, (mx + mw + x2) / 2, oy + r.h, mx + mw, oy + r.h)
                ctx.closePath(); ctx.fill()
                ctx.fillStyle = root.css(root.outColor(r.o.name), 0.9)
                ctx.fillRect(x2, r.y, 4, r.h)
                oy += r.h
            }
        }
        Connections { target: root; function onLayoutChanged() { canvas.requestPaint() } }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }

    Repeater {
        model: root.layout.left
        Text {
            required property var modelData
            x: 0; width: root.labelW
            y: modelData.ly
            horizontalAlignment: Text.AlignRight
            text: root.name(modelData.c.source) + "  " + root.k(modelData.c.tokens)
            color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
            elide: Text.ElideLeft
        }
    }
    Repeater {
        model: root.layout.right
        Text {
            required property var modelData
            x: root.width - root.labelW + 4; width: root.labelW - 4
            y: modelData.ly
            text: modelData.o.name
            color: root.outColor(modelData.o.name); font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
            elide: Text.ElideRight
        }
    }
    Text {                                                               // over the model: reading
        visible: Nox.requests.length > 0
        x: root.modelX + 6 - width / 2; y: 2
        text: "read " + root.k(Nox.totals.prompt) + " · " + root.secs(Nox.totals.promptMs)
              + (Nox.totals.promptMs > 0 ? " · " + Math.round(Nox.totals.prompt * 1000 / Nox.totals.promptMs) + "/s" : "")
              + (Nox.totals.cache > 0 ? " · cache " + root.k(Nox.totals.cache) : "")
        color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
    }
    Text {                                                               // under it: writing
        visible: Nox.requests.length > 0
        x: root.modelX + 6 - width / 2; y: root.height - height - 2
        text: "wrote " + root.k(Nox.totals.predicted) + " · " + root.secs(Nox.totals.predictedMs)
              + (Nox.totals.predictedMs > 0 ? " · " + (Nox.totals.predicted * 1000 / Nox.totals.predictedMs).toFixed(1) + "/s" : "")
        color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
    }
    Text {
        visible: root.layout.left.length === 0 && root.layout.right.length === 0
        anchors.centerIn: parent
        text: "What it reads and writes flows here."
        color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
    }
}
