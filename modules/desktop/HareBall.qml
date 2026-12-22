// HareBall.qml — the rabbit's ball, in its burrow (Burrow.qml). Drag it and let go: it flies, bounces off the walls of the
// rooms and tunnels and rolls down to a room; the rabbit fetches it. It costs nothing while it lies still.
import QtQuick
import "burrow.js" as Life

Canvas {
    id: ball
    required property var burrow       // has: floorAt, centre, middle, last (the oldest room it may roll into)
    property real px: 0                // its middle, and how fast it goes, px a ms
    property real py: 0
    property real vx: 0
    property real vy: 0
    property bool still: false         // reduced motion: it is where it would have come to rest
    signal taken()
    signal thrown(int room)
    readonly property bool flying: fly.running
    readonly property real r: 8
    width: 15; height: 15
    x: Math.round(px - 7); y: Math.round(py - 7)
    onPaint: {
        const c = getContext("2d")
        c.reset()
        Life.BALL.rows.forEach((line, j) => { for (let i = 0; i < 5; i++) if (line[i] !== ".") { c.fillStyle = Life.COLORS[line[i]]; c.fillRect(i * 3, j * 3, 3, 3) } })
    }
    // the hollow at x: [its ceiling, its floor], over the rooms and the tunnels between them
    function hollow(x) {
        let top = 1e9, bottom = -1e9
        for (let i = 0; i <= burrow.last; i++) {
            const rx = i ? 84 : 128, ry = i ? 52 : 82, a = burrow.middle(i), d = (x - a) / rx
            if (Math.abs(d) < 1) { const h = ry * Math.sqrt(1 - d * d); top = Math.min(top, burrow.centre(i) - h); bottom = Math.max(bottom, burrow.centre(i) + h) }
            if (i === burrow.last) break
            const u = (x - a) / (burrow.middle(i + 1) - a)                // how far along the tunnel to the next one
            if (u < 0 || u > 1) continue
            let lo = 0, hi = 1
            for (let k = 0; k < 12; k++) { const m = (lo + hi) / 2; if (1.5 * m * (1 - m) + m * m * m < u) lo = m; else hi = m }
            const mid = burrow.floorAt(i) - 30 + (burrow.floorAt(i + 1) - burrow.floorAt(i)) * lo * lo * (3 - 2 * lo)
            top = Math.min(top, mid - 25); bottom = Math.max(bottom, mid + 25)
        }
        return [top + r, bottom - r]
    }
    function ends() {                  // how far it can go: the far walls of today's room and of the last one
        const out = burrow.middle(0) > 0 ? -1 : 1
        const a = burrow.middle(0) + out * 112, b = burrow.middle(burrow.last) - out * (burrow.last ? 70 : 112)
        return [Math.min(a, b), Math.max(a, b)]
    }
    function put(x, y) {
        const e = ends(), nx = Math.max(e[0], Math.min(e[1], x)), h = hollow(nx)
        px = nx; py = Math.max(h[0], Math.min(h[1], y))
    }
    function rest() { fly.stop(); vx = vy = 0; put(burrow.middle(0) + 92, 1e6) }      // where it lies when nobody has it
    function step(dt) {
        const e = ends()
        vy += .0016 * dt
        px += vx * dt; py += vy * dt
        if (px < e[0] || px > e[1]) { px = Math.max(e[0], Math.min(e[1], px)); vx *= -.6 }
        const h = hollow(px)
        if (py < h[0]) { py = h[0]; vy = Math.abs(vy) * .4 }
        if (py >= h[1]) {
            py = h[1]
            vy = vy > .12 ? -vy * .5 : 0
            vx = (vx + (hollow(px + 3)[1] - hollow(px - 3)[1]) / 6 * .0011 * dt) * Math.pow(.9985, dt)      // down the slope
        }
    }
    function toss() {
        if (still) { for (let i = 0; i < 260; i++) step(16); over(); return }
        fly.quiet = 0; fly.since = 0
        fly.start()
    }
    function over() {
        fly.stop()
        let near = 0
        for (let i = 1; i <= burrow.last; i++) if (Math.abs(px - burrow.middle(i)) < Math.abs(px - burrow.middle(near))) near = i
        thrown(near)
    }
    FrameAnimation {
        id: fly
        property real quiet: 0
        property real since: 0
        onTriggered: {
            const dt = Math.min(40, frameTime * 1000)
            for (let left = dt; left > 0; left -= 8) ball.step(Math.min(8, left))
            since += dt
            quiet = Math.abs(ball.vx) < .02 && ball.vy === 0 ? quiet + dt : 0
            if (quiet > 180 || since > 4500) ball.over()
        }
    }
    MouseArea {
        id: hand
        anchors.fill: parent
        anchors.margins: -7
        enabled: ball.visible
        preventStealing: true
        hoverEnabled: true
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        Accessible.role: Accessible.Button
        Accessible.name: "Throw the ball"
        property var path: []
        onPressed: { fly.stop(); path = []; ball.taken() }
        onPositionChanged: ev => {
            if (!pressed) return
            const at = mapToItem(ball.parent, ev.x, ev.y)
            path = path.concat([[at.x, at.y, Date.now()]]).slice(-6)
            ball.put(at.x, at.y)
        }
        onReleased: {
            const now = Date.now(), l = path.filter(p => now - p[2] < 120)
            const a = l[0], b = l[l.length - 1], dt = l.length > 1 ? Math.max(8, b[2] - a[2]) : 0
            ball.vx = dt ? Math.max(-1.6, Math.min(1.6, (b[0] - a[0]) / dt)) : 0
            ball.vy = dt ? Math.max(-1, Math.min(1, (b[1] - a[1]) / dt)) : 0
            ball.toss()
        }
    }
}
