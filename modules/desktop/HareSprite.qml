// A 48 × 48 pixel grid. Only redraw when the pose changes, including while idle.
import QtQuick

Canvas {
    id: sprite
    property int pixel: 3
    property bool sleeping: false
    property string mood: "Happy"
    onSleepingChanged: {
        if (still || !visible) rest()
        else {
            const reverse = pose === "settle" || pose === "wake"
            startPose(sleeping ? "settle" : "wake", reverse ? 10-frame : 0)
        }
    }
    onMoodChanged: requestPaint()
    property bool still: false
    property bool facingLeft: true
    property string pose: "rest"
    property int frame: 0
    property int idleStep: 0
    property bool inhale: false
    readonly property var lengths: ({ walk: 9, dance: 24, hop: 9, blink: 2, sniff: 10, feed: 23, play: 21, wash: 24, settle: 11, wake: 11 })
    readonly property bool animating: visible && !still && pose !== "rest"
    readonly property bool waiting: visible && !sleeping && !still && pose === "rest"
    readonly property int recline: pose === "settle" ? frame : pose === "wake" ? 10-frame : sleeping ? 10 : 0
    implicitWidth: 48 * pixel
    implicitHeight: implicitWidth
    antialiasing: false
    smooth: false
    onPoseChanged: requestPaint()
    onFrameChanged: requestPaint()
    onFacingLeftChanged: requestPaint()
    onPixelChanged: requestPaint()
    onInhaleChanged: requestPaint()
    onStillChanged: rest()
    onVisibleChanged: if (!visible) rest()
    onReclineChanged: requestPaint()
    function rest() {
        hold.stop()
        frame = 0
        pose = "rest"
        inhale = false
        requestPaint()
    }
    function play(action) {
        if (sleeping || !visible || !["walk","dance","hop","play","blink","feed","wash","sniff"].includes(action)) return
        startPose(action)
    }
    function startPose(action, first = 0) {
        hold.stop()
        inhale = false
        frame = first
        pose = action
        if (still) hold.restart()
        else ticks.restart()
    }
    Timer { id: hold; interval: 1100; onTriggered: sprite.rest() }
    Timer {
        interval: 5700
        running: sprite.waiting
        onTriggered: sprite.play(++sprite.idleStep % 3 === 0 ? "sniff" : "blink")
    }
    Timer {
        interval: 1350
        running: sprite.visible && sprite.sleeping && !sprite.still && sprite.pose === "rest"
        repeat: true
        onTriggered: sprite.inhale = !sprite.inhale
    }
    Timer {
        id: ticks
        running: sprite.animating
        interval: 85
        repeat: true
        onTriggered: {
            if (sprite.frame + 1 >= sprite.lengths[sprite.pose]) sprite.rest()
            else sprite.frame++
        }
    }

    onPaint: {
        const c = getContext("2d")
        c.reset()
        c.clearRect(0, 0, width, height)
        c.scale(pixel, pixel)
        if (!facingLeft) { c.translate(48, 0); c.scale(-1, 1) }
        const ink = "#362f32", fur = "#fff8f3", shade = "#d6d3ce"
        const white = "#ffffff", rose = "#df738c"
        const snack = pose === "feed" && frame < 19
        const brushing = pose === "wash", sniff = pose === "sniff"
        const bounce = pose === "play" ? frame%10 : frame
        const rise = !still && (pose === "hop" || pose === "walk" || pose === "play") ? [0,-1,1,3,4,3,1,-1,0,0][bounce] || 0 : 0
        const chew = snack && !still && frame%5 >= 3 ? 1 : 0
        const twitch = sniff ? [0,1,2,1,0,0,1,2,1,0][frame] : 0
        const nod = pose === "dance" ? [0, 1, 3, 4, 2, 0, -1, 0][frame % 8] : 0
        const closed = nod >= 3 || recline > 1 || mood === "Sleepy" || pose === "blink" || chew || brushing
        function box(x,y,w,h,color) { c.fillStyle = color; c.fillRect(x,y,w,h) }
        function oval(x,y,w,h,color) {
            for (let i=0; i<h; ++i) {
                const v = (i+.5)*2/h-1
                const d = Math.floor(w*.5*(1-Math.sqrt(1-v*v))+.35)
                box(x+d,y+i,w-2*d,1,color)
            }
        }
        function puff(x,y,w,h) {
            oval(x,y,w,h,ink)
            oval(x+1,y+1,w-2,h-2,shade)
            oval(x+1,y+1,w-3,h-3,fur)
        }
        // Inclusive scanline pairs keep the outline crisp at every widget scale.
        function rows(y, spans, color) {
            for (let i=0; i<spans.length; i+=2)
                box(spans[i],y+i/2,spans[i+1]-spans[i]+1,1,color)
        }
        const grey = "#a19b99", soot = "#675f5e"
        // Fold the legs under the chest, then extend the hind foot as the hip rolls.
        if (recline >= 4) {
            const roll = recline-4
            const lift = 6-roll
            const breath = inhale ? 1 : 0
            oval(5,44,39,4,"#55231b27")
            puff(35,35-lift,8,8)
            puff(25+roll,41,9+roll,5)
            puff(14,29-lift-breath,25,17+lift+breath)
            oval(18,36-lift,15,8+lift,white)
            puff(25,36-Math.floor(lift/2),12,9)
            puff(9,41-Math.floor(lift/2),14,5)
            puff(18,40,9,5)
            // Ears lie back along the spine. The chin comes to rest on a paw.
            c.save()
            c.translate(0,-lift)
            for (let j=0; j<2; ++j) {
                for (let i=0; i<17; ++i) {
                    const y = 30 + 2*j - Math.round(i*(lift+3-j*2)/16)
                    const h = i===16 ? 2 : i>=14 ? 4 : 6
                    box(12+i+j*2,y,h>2 ? 2 : 1,h,ink)
                    if (i<16) box(12+i+j*2,y+1,1,h-2,j ? fur : shade)
                    if (i<14) box(12+i+j*2,y+2,1,2,j ? "#c4aaa3" : grey)
                }
            }
            puff(5,31,17,13)
            oval(3,38,10,6,ink); oval(4,38,9,5,fur)
            box(4,39,2,1,soot); box(5,40,1,1,soot)
            box(9,37,6,1,ink); box(10,38,4,1,ink)
            box(7,40,5,1,grey); box(11,41,3,1,grey)
            c.restore()
            if (recline === 10) {
                const y = inhale ? 18 : 20
                box(7,y,5,1,grey); box(7,y+4,5,1,grey)
                for (let i=1;i<4;i++) box(11-i,y+i,1,grey)
            }
            return
        }
        oval(10+Math.max(0,rise),44,30-2*Math.max(0,rise),4,"#55231b27")
        c.translate(0,-rise)
        puff(33,36,8,8)
        // Haunch, breast and long foreleg.
        puff(10,32,17,13)
        rows(34,[16,22,17,23,17,23,16,24,16,24,15,24,14,24,15,24,16,24,17,24],grey)
        rows(23,[20,29,18,31,18,32,18,33,18,34,17,35,18,35,17,36,17,36,16,37,17,37,17,37,18,37,18,37,19,37,19,37,20,37,20,37,21,36,22,36,22,35,23,34,24,33],ink)
        rows(24,[20,29,19,31,19,32,19,33,18,34,19,34,18,35,18,35,17,36,18,36,18,36,19,36,19,36,20,36,20,36,21,36,21,36,22,35,23,35,23,34,24,33],shade)
        rows(25,[25,30,23,31,22,32,21,33,22,34,21,34,20,35,20,35,20,35,20,35,21,35,21,35,22,35,22,35,23,35,23,35,24,34,24,34,25,33],fur)
        rows(37,[27,27,27,28,28,28,28,29,29,29,29,30,30,30,30,31],grey)
        for (const x of [13,23,30]) {
            puff(x,42,7,4)
            box(x+2,44,1,1,grey); box(x+4,44,1,1,grey)
        }
        c.save()
        c.translate(-twitch - Math.round(nod/2), 2*recline+chew-twitch+nod)
        // The far ear turns away. The near one catches the light.
        function ear(y, spans, near) {
            for (let i=0; i<spans.length; i+=2) {
                const lean = Math.round((13-i/2)*(recline*.17 + twitch*.12 + nod*.08 + (rise > 0 ? .28 : 0)))
                const x = spans[i]+(near ? lean : -lean), w = spans[i+1]-spans[i]+1
                box(x,y+i/2,w,1,ink)
                if (i && w>2) box(x+1,y+i/2,w-2,1,near ? fur : shade)
                if (i>=4 && w>4) box(x+2,y+i/2,w-4,1,i>18 ? soot : near ? "#c4aaa3" : grey)
            }
        }
        ear(5,[18,20,16,21,15,21,15,21,14,21,14,21,15,21,15,21,16,21,17,21,17,22,18,22,18,22],false)
        ear(4,[26,27,24,28,23,28,22,29,22,29,21,29,21,29,21,29,21,29,21,29,21,28,21,28,21,27,22,26,22,25],true)
        rows(15,[19,22,16,24,14,25,13,26,12,27,12,27,11,27,10,28,8,28,8,29,8,28,9,27,12,26,15,25,19,23],ink)
        rows(16,[19,22,16,24,14,25,13,26,13,26,12,26,11,27,9,27,9,28,9,27,10,26,13,25,16,24,20,22],shade)
        rows(16,[19,21,17,23,15,24,14,25,14,26,13,26,12,26,10,27,10,26,11,25,16,24,19,22],fur)
        if (closed) {
            box(17,21,5,1,ink); box(18,22,3,1,ink)
        } else {
            oval(17,18,4,4,ink); box(17,21,1,1,ink)
            box(19,19,1,1,white)
        }
        // Split muzzle and whiskers.
        box(9,23,3,1,soot); box(10,24,1,2,ink)
        box(9,26,1,1,ink); box(11,26,3,1,ink)
        box(13,23,1,1,grey); box(15,24,1,1,grey)
        box(15,23,6,1,grey); box(21,24,3,1,grey)
        box(14,25,3,1,grey); box(17,26,3,1,grey)
        box(5,24,4,1,grey); box(3,25,2,1,grey)
        if (snack) {
            const bite = 2*Math.floor(frame/5)
            box(9,27,3,8-bite,"#ff973e"); box(9,30-bite/2,5,4-bite/2,"#ffad41")
            box(8,34-bite,2,4,"#6db25d"); box(6,36-bite,3,2,"#96ca58")
            puff(12,31-bite/2,8,5)
            if (chew) box(6,27+frame%5,1,1,"#ff973e")
        }
        c.restore()
        if (pose === "dance") {
            const y = 16 - frame % 12
            const x = frame < 12 ? 37 : 39
            box(x, y, 2, 8, ink); box(x, y, 5, 2, ink)
            oval(x-3, y+6, 5, 4, ink); box(x-2, y+7, 3, 2, rose)
        }
        if (brushing) {
            const stroke = [0,1,3,5,7,6,4,2][frame%8]
            const x = 23+stroke, y = 18+stroke
            box(x+3,y-3,3,5,soot)
            box(x,y,10,4,ink); box(x+1,y+1,8,2,"#c98856")
            for (let i=1;i<9;i+=2) box(x+i,y+4,1,2,grey)
            if (stroke >= 3 || still) {
                box(38,13,5,1,"#ffc467"); box(40,11,1,5,"#ffc467")
                box(44,17,1,1,white)
            }
        }
        if (pose === "play") {
            const y = 39-[0,4,8,11,12,11,8,4,1,0][bounce]
            oval(2,y,8,8,ink); oval(3,y+1,6,6,"#ef775d")
            box(4,y+2,2,1,white); box(3,y+4,6,1,"#ffbf6a")
        }
        if (mood === "Muddy") { oval(27,38,4,3,"#b7836b"); box(25,40,1,1,"#b7836b") }
        if (pose === "rest" && ["Hungry","Bored","Sleepy"].includes(mood)) {
            box(39,12,2,4,"#ffa532"); box(39,17,2,2,"#ffa532")
        } else if ((pose === "play" && (frame >= 9 || still)) || (pose === "feed" && !snack)) {
            const y = still ? 10 : 25-frame
            box(3,y,2,2,rose); box(6,y,2,2,rose)
            box(3,y+1,5,2,rose); box(4,y+3,3,1,rose); box(5,y+4,1,1,rose)
        }
    }
}
