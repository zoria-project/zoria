// Fixed particle pool. Only the small flake nodes move, no screen-sized Canvas.
import QtQuick
import "snow.js" as Snow

Item {
    id: field
    property var edges: []
    property string style: "pixel"
    property color ink: "#eef8ff"
    property int density: 48
    property bool visitor: true
    readonly property bool running: visible && width > 0 && height > 0
    readonly property int count: flakes.count
    property real elapsed: 0
    property real visitAt: 60 + Math.random() * 120
    property double lastTick: 0
    onRunningChanged: lastTick = 0

    onEdgesChanged: {
        for (let i = 0; i < flakes.count; ++i) {
            const f = flakes.itemAt(i)
            if (f && f.edge && !Snow.supported(edges, f.edge)) f.release()
        }
    }

    Timer {
        interval: 50
        repeat: true
        running: field.running
        onTriggered: {
            const now = Date.now()
            const dt = field.lastTick ? Math.max(0, Math.min(0.1, (now - field.lastTick) / 1000)) : 0.05
            field.lastTick = now
            field.elapsed += dt
            const wind = 52 * Math.pow(Math.sin(field.elapsed * 0.19), 9)
            for (let i = 0; i < flakes.count; ++i) {
                const f = flakes.itemAt(i)
                if (f) f.advance(dt, wind)
            }
            if (field.visitor && field.elapsed >= field.visitAt) {
                sled.x += 105 * dt
                if (sled.x > field.width) {
                    sled.x = -sled.width
                    field.visitAt = field.elapsed + 120 + Math.random() * 180
                }
            }
        }
    }

    Repeater {
        id: flakes
        model: Math.min(160, Math.round(field.density * field.width * field.height / 1000000))
        delegate: Rectangle {
            id: flake
            readonly property real depth: Math.random()
            readonly property real phase: Math.random() * 6.28
            property var edge: null
            property real rest: 0
            property real slip: 0
            width: 2 + Math.floor(depth * 4)
            height: width
            color: field.ink
            opacity: 0.42 + depth * 0.55
            radius: field.style === "soft" ? width / 2 : 0
            rotation: field.style === "diamond" ? 45 : 0
            Component.onCompleted: {
                x = Math.random() * field.width
                y = Math.random() * field.height
            }
            function release() {
                edge = null
                slip = x < field.width / 2 ? -68 : 68
            }
            function advance(dt, wind) {
                if (edge) {
                    rest -= dt
                    if (rest > 0) return
                    release()
                }
                x += dt * (wind + slip + 12 * Math.sin(field.elapsed + phase))
                slip *= Math.max(0, 1 - 4 * dt)
                if (x < -width) x = field.width
                if (x > field.width) x = -width
                const dy = dt * (30 + depth * 50)
                const hit = Snow.landing(field.edges, x + width / 2, y + height, y + height + dy)
                if (hit) {
                    edge = hit
                    y = hit.y - height
                    rest = 4 + Math.random() * 9
                } else if (y > field.height) {
                    y = -height
                    x = Math.random() * field.width
                } else y += dy
            }
        }
    }

    // A tiny cat on a brass runner. Draw once per visit.
    Canvas {
        id: sled
        width: 54; height: 30
        x: -width; y: Math.round(field.height * 0.7)
        visible: field.visitor && field.elapsed >= field.visitAt
        onVisibleChanged: if (visible) requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.fillStyle = "#e4ae61"
            ctx.fillRect(3, 25, 45, 3)
            ctx.fillRect(48, 21, 4, 5)
            ctx.fillRect(10, 21, 4, 4)
            ctx.fillRect(35, 21, 4, 4)
            ctx.fillStyle = "#303043"
            ctx.fillRect(13, 11, 24, 11)
            ctx.fillRect(25, 5, 16, 12)
            ctx.fillRect(25, 1, 4, 5)
            ctx.fillRect(37, 1, 4, 5)
            ctx.fillRect(5, 16, 9, 4)
            ctx.fillRect(3, 10, 4, 8)
            ctx.fillStyle = "#ffda80"
            ctx.fillRect(30, 9, 3, 3)
            ctx.fillRect(37, 9, 3, 3)
            ctx.fillStyle = "#e5584e"
            ctx.fillRect(22, 14, 17, 3)
            ctx.fillRect(11, 8, 12, 4)
            ctx.fillRect(19, 11, 5, 4)
        }
    }
}
