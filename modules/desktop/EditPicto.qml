// EditPicto.qml — a small picture of a screen with a panel on it: what a button of the edit mode's strip does, drawn instead
// of written (modules/desktop/EditStrip.qml). `edge` is where that panel stands, so the picture shows the screen as it is.
import QtQuick
import qs.config

Canvas {
    id: root
    property string kind: "always"
    property string edge: "top"
    property color ink: Theme.fg
    property color paper: Theme.bg
    width: 46; height: 30
    onKindChanged: requestPaint()
    onEdgeChanged: requestPaint()
    onInkChanged: requestPaint()
    onPaperChanged: requestPaint()
    onPaint: {
        const c = getContext("2d"), W = width, H = height, side = edge === "left" || edge === "right"
        c.reset()
        const along = side ? H : W, deep = side ? W : H
        // a rectangle given along the panel's edge and away from it
        const at = (a, d, l, t) => edge === "top" ? [a, d, l, t] : edge === "bottom" ? [a, H - d - t, l, t] : edge === "left" ? [d, a, t, l] : [W - d - t, a, t, l]
        const fill = (r, k) => { c.fillStyle = k; c.fillRect(r[0], r[1], r[2], r[3]) }
        const line = (r, dashed) => {
            c.strokeStyle = String(ink); c.lineWidth = 1
            const x0 = r[0] + 0.5, y0 = r[1] + 0.5, x1 = r[0] + r[2] - 0.5, y1 = r[1] + r[3] - 0.5
            const seg = (ax, ay, bx, by) => {
                const n = Math.max(1, Math.round(Math.hypot(bx - ax, by - ay) / (dashed ? 3 : 1e6)))
                for (let i = 0; i < n; i += 2) { c.beginPath(); c.moveTo(ax + (bx - ax) * i / n, ay + (by - ay) * i / n); c.lineTo(ax + (bx - ax) * Math.min(n, i + 1) / n, ay + (by - ay) * Math.min(n, i + 1) / n); c.stroke() }
            }
            seg(x0, y0, x1, y0); seg(x1, y0, x1, y1); seg(x1, y1, x0, y1); seg(x0, y1, x0, y0)
        }
        const soft = String(Qt.tint(paper, Qt.rgba(ink.r, ink.g, ink.b, 0.55))), strong = String(ink), thick = 5
        const arrow = (a, d0, d1) => {           // along the depth, its head at d1
            const s = at(a - 0.5, Math.min(d0, d1), 1.6, Math.abs(d1 - d0)); fill(s, strong)
            const dir = d1 > d0 ? 1 : -1
            for (let i = 0; i < 4; i++) fill(at(a - i - 0.5, d1 - dir * i - (dir > 0 ? 1 : 0), 2 * i + 1.6, 1), strong)
        }
        line([0, 0, W, H], false)
        const m = 4, len = along - 2 * m
        if (kind === "always") { fill(at(m, m, len, thick), strong); fill(at(m + 5, m + thick + 3, len - 10, deep - 2 * m - thick - 3), soft) }
        else if (kind === "autohide") { fill(at(m + 5, m + 3, len - 10, deep - 2 * m - 3), soft); line(at(m, 2, len, thick + 1), true); arrow(along / 2, deep - 9, m + thick + 1) }
        else if (kind === "dodge") { line(at(m, m, len, thick), true); fill(at(along * 0.42, m + 1, along * 0.45, deep - 2 * m - 2), soft); line(at(along * 0.42, m + 1, along * 0.45, deep - 2 * m - 2), false) }
        else if (kind === "cover") { fill(at(along * 0.3, m + 2, along * 0.45, deep - 2 * m - 2), soft); fill(at(m, m, len, thick), strong) }
        else if (kind === "floating") { fill(at(m + 6, m + 2, len - 12, thick), strong); fill(at(m + 5, m + thick + 6, len - 10, deep - 2 * m - thick - 6), soft) }
        else if (kind === "pieces") { const p = (len - 8) / 3; for (let i = 0; i < 3; i++) fill(at(m + i * (p + 4), m, p, thick), strong); fill(at(m + 5, m + thick + 3, len - 10, deep - 2 * m - thick - 3), soft) }
        else if (kind === "copy") { fill(at(m, m, len, thick), strong); line(at(m, deep - m - thick, len, thick), false); arrow(along / 2, m + thick + 2, deep - m - thick - 2) }
        else if (kind === "narrow") { for (let i = 0; i < 5; i++) fill(at(m + i * (len / 5), m, len / 5 - 2, 3), strong) }
        else if (kind === "wide") { for (let i = 0; i < 4; i++) { fill(at(m + i * (len / 4), m, 3, 4), strong); fill(at(m + i * (len / 4), m + 6, 3, 12), soft) } }
        else if (kind === "panel") { fill(at(m, m, len, thick), strong) }
        else if (kind === "empty") { line(at(m, m, len, thick + 1), true) }
    }
}
