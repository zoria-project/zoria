// The rabbit on its grid (hareShape.js). It redraws only when the pose changes, also while idle.
import QtQuick
import "hareShape.js" as Shape

Canvas {
    id: sprite
    property int pixel: 3
    property bool sleeping: false
    property bool still: false                // reduced motion: one picture for each thing it does
    property bool facingLeft: true
    property string food: "#f2b01e"
    property string head: "nothing"           // what it wears (hareShape.js)
    property string body: "nothing"
    property string dye: "own"
    property bool held: false                 // picked up: it hangs there and looks about
    property bool busy: false                 // it minds a kettle or a rod: it stays where it is and only blinks
    property bool stands: false               // up on its hind legs, for as long as that is so
    property int buried: 0                    // hiding: so many of its rows are under the ground
    property string pose: "rest"
    property int frame: 0
    property int idleStep: 0
    property bool inhale: false
    readonly property var lengths: ({ walk: 9, hop: 9, blink: 2, sniff: 12, dance: 24, feed: 20, play: 18, dig: 24, greet: 40, stroke: 16, call: 16 })
    readonly property bool animating: visible && !still && pose !== "rest"
    readonly property bool waiting: visible && !sleeping && !still && pose === "rest"
    // greet: out of the ground (that many rows still under it), a hop, and up on its hind legs for a moment
    readonly property int sunk: pose === "greet" && !still ? Math.max(0, 44 - frame * 4) : buried
    readonly property int rise: pose === "greet" && !still && frame > 12 && frame < 22 ? [1, 4, 6, 7, 7, 6, 4, 2, 1][frame - 13] : still || ["walk", "hop", "play"].indexOf(pose) < 0 ? 0 : [0, 1, 4, 6, 7, 6, 4, 1, 0][frame % 9]
    readonly property string shape: sleeping ? "sleep" : held || buried > 0 || (stands && (pose === "rest" || pose === "blink")) ? "up" : pose === "dig" ? "dig" : pose === "sniff" || pose === "call" || (pose === "greet" && rise < 2) ? "up"
        : pose === "dance" ? (Math.floor(frame / 4) % 2 ? "up" : "sit") : rise > 1 ? "hop" : "sit"
    implicitWidth: Shape.W * pixel
    implicitHeight: Shape.H * pixel
    antialiasing: false
    smooth: false
    onPoseChanged: requestPaint()
    onFrameChanged: requestPaint()
    onFacingLeftChanged: requestPaint()
    onPixelChanged: requestPaint()
    onInhaleChanged: requestPaint()
    onHeadChanged: requestPaint()
    onBodyChanged: requestPaint()
    onDyeChanged: requestPaint()
    onHeldChanged: { rest(); requestPaint() }
    onBuriedChanged: requestPaint()
    onStandsChanged: requestPaint()
    onSleepingChanged: { rest(); requestPaint() }
    onStillChanged: rest()
    onVisibleChanged: if (!visible) rest()
    function rest() { hold.stop(); frame = 0; pose = "rest"; inhale = false; requestPaint() }
    function play(action) {
        if (sleeping || !visible || !lengths[action]) return
        hold.stop()
        frame = 0
        pose = action
        if (still) hold.restart()
        else ticks.restart()
    }
    Timer { id: hold; interval: 1100; onTriggered: sprite.rest() }
    Timer {
        interval: 5700
        running: sprite.waiting
        onTriggered: sprite.play(++sprite.idleStep % 3 === 0 && !sprite.busy ? "sniff" : "blink")
    }
    Timer {
        interval: 1350
        running: sprite.visible && sprite.sleeping && !sprite.still
        repeat: true
        onTriggered: sprite.inhale = !sprite.inhale
    }
    Timer {
        id: ticks
        running: sprite.animating
        interval: 85
        repeat: true
        onTriggered: if (sprite.frame + 1 >= sprite.lengths[sprite.pose]) sprite.rest(); else sprite.frame++
    }
    onPaint: {
        const c = getContext("2d")
        c.reset()
        c.clearRect(0, 0, width, height)
        c.scale(pixel, pixel)
        if (!facingLeft) { c.translate(Shape.W, 0); c.scale(-1, 1) }
        if (pose === "greet" && !still && frame < 24) {      // the hole it comes out of
            const half = frame < 16 ? 15 : 15 - (frame - 16) * 2
            c.fillStyle = "#8b8174"; c.fillRect(24 - half, 44, half * 2, 2)
            c.fillStyle = "#030303"; c.fillRect(25 - half, 45, half * 2 - 2, 1)
        }
        const closed = pose === "blink" || pose === "stroke" || (pose === "feed" && frame % 5 >= 3)
        for (const r of Shape.runs(shape, { closed: closed, breath: sleeping && inhale, low: pose === "stroke", head: head, body: body, dye: dye })) { c.fillStyle = r[3]; c.fillRect(r[0], r[1] - rise + sunk, r[2], 1) }
        function dot(x, y, w, h, color) { c.fillStyle = color; c.fillRect(x, y, w, h) }
        if (pose === "feed" && frame < 16) { const left = 7 - Math.floor(frame / 3); for (let i = 0; i < left; i++) dot(i < 2 ? 1 + i : 1 + Math.floor(i / 2), 32 + i, i < 4 ? 3 : 2, 1, food) }
        else if (pose === "feed" || (pose === "play" && frame > 9) || (pose === "stroke" && frame > 5)) { const y = still ? 8 : 24 - frame; dot(1, y, 2, 2, "#e58aa8"); dot(4, y, 2, 2, "#e58aa8"); dot(1, y + 1, 5, 2, "#e58aa8"); dot(2, y + 3, 3, 1, "#e58aa8"); dot(3, y + 4, 1, 1, "#e58aa8") }
        if (pose === "play") { const y = 39 - [0, 4, 8, 11, 12, 11, 8, 4, 1][frame % 9]; dot(1, y, 4, 6, "#f2b01e"); dot(0, y + 1, 6, 4, "#f2b01e"); dot(2, y + 1, 1, 1, "#ffffff") }
        if (pose === "dance") { const y = 18 - frame % 12, x = frame < 12 ? 37 : 39; dot(x, y, 1, 7, "#f3e9d2"); dot(x, y, 4, 1, "#f3e9d2"); dot(x - 2, y + 6, 3, 2, "#f3e9d2") }
        if (pose === "dig") for (let i = 0; i < 3; i++) { const t = (frame + i * 3) % 9; dot(4 - i + Math.floor(t / 3), 42 - Math.round(t * (8 - t) / 2.4), 1, 1, "#8b8174") }
        if (sleeping && !still) { const y = inhale ? 18 : 20; dot(4, y, 4, 1, "#7d7468"); dot(6, y + 1, 1, 1, "#7d7468"); dot(5, y + 2, 1, 1, "#7d7468"); dot(4, y + 3, 4, 1, "#7d7468") }
    }
}
