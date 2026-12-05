// ScanWheel.qml — a window's menu as a wheel under the pointer (the "hud" scanner style, MAXIMALIST).
// Six fields round the pointer: only the direction counts, at any distance past a small dead zone in the middle, so
// the hand learns it. Close sits at the top and Kill at the bottom, never side by side; Kill asks a second time. Move
// puts out a second ring with the workspaces.
// Mouse: move to choose, click (left or middle) to take, right click or a click in the middle to put it away; the
// scroll wheel goes round the fields (or the workspaces); opened by holding the middle button (in the scanner), a
// release past the dead zone takes the field at once. The overlay hands the pointer here (pointAt, scroll, pick,
// release): the wheel itself catches no mouse. Keys: arrows go round, Enter takes, the letters C P T K M F go straight
// to one, 1-9 move the window to that workspace, Esc steps back.
import QtQuick
import QtQuick.Shapes
import qs.config
import qs.services
import qs.components

Item {
    id: wheel
    property var win
    readonly property var acts: Scan.actionsFor(win)
    readonly property real outer: 118
    readonly property real inner: 42
    readonly property real ringIn: outer + 8
    readonly property real ringOut: outer + 50
    readonly property real cx: width / 2
    readonly property real cy: height / 2
    readonly property int places: Math.max(1, Math.min(10, KWin.count))
    readonly property color ink: Theme.markInk
    width: (ringOut + 8) * 2
    height: width

    property int current: -1            // the field the pointer points at, or the keys or the scroll wheel chose
    property bool moving: false         // the workspace ring is out
    property int ringCurrent: -1
    property string armed: ""
    readonly property real dead: 14     // the dead zone in the middle: no direction yet
    property bool travelled: false      // the pointer has left the dead zone since the wheel opened

    function close() { Scan.closeMenu() }
    function angleOf(i) { return -90 + i * 60 }                              // the middle of field i, clockwise from the top
    function ringAngle(j) { return angleOf(4) + j * 360 / places }           // workspace j+1, starting at Move
    function rad(d) { return d * Math.PI / 180 }
    function px(radius, deg) { return cx + radius * Math.cos(rad(deg)) }
    function py(radius, deg) { return cy + radius * Math.sin(rad(deg)) }
    function norm(d) { return ((d % 360) + 360) % 360 }
    function hit(x, y) {
        const dx = x - cx, dy = y - cy, d = Math.hypot(dx, dy)
        const deg = Math.atan2(dy, dx) * 180 / Math.PI
        if (moving && d >= ringIn - 2)
            return { ring: Math.floor(norm(deg - ringAngle(0) + 180 / places) / (360 / places)) % places, field: -1 }
        if (d >= dead) return { ring: -1, field: Math.floor(norm(deg + 90 + 30) / 60) % 6 }
        return { ring: -1, field: -1 }
    }
    // ---- the pointer, from the overlay (x, y in the wheel's own coordinates)
    function pointAt(x, y) {
        const h = hit(x, y)
        if (h.ring >= 0) { ringCurrent = h.ring; return }
        ringCurrent = -1
        if (h.field >= 0) travelled = true
        if (h.field !== current) {
            current = h.field
            if (armed !== "" && h.field >= 0 && acts[h.field].key !== armed) armed = ""
        }
    }
    function scroll(delta) { if (delta !== 0) step(delta < 0 ? 1 : -1) }       // down goes clockwise
    function pick() {                                   // a click: take what is chosen; nothing chosen puts it away
        if (moving && ringCurrent >= 0) moveTo(ringCurrent + 1)
        else if (current >= 0) choose(current)
        else close()
    }
    function release() { if (travelled && (current >= 0 || (moving && ringCurrent >= 0))) pick() }   // the end of a held gesture
    function choose(i) {
        const a = acts[i]
        if (!a || !a.enabled) return
        current = i
        if (a.more) { moving = !moving; ringCurrent = -1; return }
        if (a.sure && armed !== a.key) { armed = a.key; disarm.restart(); return }
        Scan.run(a.key, win)
        close()
    }
    function moveTo(n) {
        if (!win || !acts[4].enabled || n < 1 || n > places || n === win.ws) return
        Scan.run("move", win, n)
        close()
    }
    function step(d) {
        if (moving) { ringCurrent = ((ringCurrent < 0 ? 0 : ringCurrent + d) + places) % places; return }
        armed = ""
        let i = current < 0 ? (d > 0 ? -1 : 0) : current
        for (let n = 0; n < 6; n++) { i = (i + d + 6) % 6; if (acts[i].enabled) break }
        current = i
    }
    // the overlay hands the keys here while the wheel is out; true when taken
    function key(ev) {
        const k = ev.key
        if (k === Qt.Key_Escape) { if (armed !== "") armed = ""; else if (moving) moving = false; else close(); return true }
        if (k === Qt.Key_Right || k === Qt.Key_Down || k === Qt.Key_Tab) { step(1); return true }
        if (k === Qt.Key_Left || k === Qt.Key_Up || k === Qt.Key_Backtab) { step(-1); return true }
        if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space) {
            if (moving && ringCurrent >= 0) moveTo(ringCurrent + 1)
            else if (current >= 0) choose(current)
            return true
        }
        const t = String(ev.text)
        if (/^[0-9]$/.test(t)) { moveTo(t === "0" ? 10 : Number(t)); return true }
        const i = acts.findIndex(a => a.letter === t.toUpperCase())
        if (i >= 0) { choose(i); return true }
        return false
    }
    Timer { id: disarm; interval: 3000; onTriggered: wheel.armed = "" }

    scale: 1
    opacity: 1
    NumberAnimation on scale { from: 0.82; to: 1; duration: Config.reducedMotion ? 0 : 150; easing.type: Easing.OutCubic }
    NumberAnimation on opacity { from: 0; to: 1; duration: Config.reducedMotion ? 0 : 110 }

    // a dashed ring outside the fields: the instrument's scale
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Theme.alpha(wheel.ink, 0.35); strokeWidth: 1
            strokeStyle: ShapePath.DashLine; dashPattern: [1, 5]
            fillColor: "transparent"
            PathAngleArc { centerX: wheel.cx; centerY: wheel.cy; radiusX: wheel.outer + 4; radiusY: wheel.outer + 4; startAngle: 0; sweepAngle: 360 }
        }
    }

    Repeater {                                          // the six fields
        model: 6
        delegate: Shape {
            id: field
            required property int index
            readonly property var act: wheel.acts[index]
            readonly property bool lit: wheel.current === index && act.enabled
            readonly property bool armedHere: wheel.armed === act.key
            readonly property real a0: wheel.angleOf(index) - 30 + 1.6
            readonly property real a1: wheel.angleOf(index) + 30 - 1.6
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                fillColor: field.armedHere ? Theme.critical : field.lit ? wheel.ink
                         : field.act.on || (field.act.more && wheel.moving) ? Theme.alpha(wheel.ink, 0.18) : Theme.alpha(Theme.bg, 0.92)
                strokeColor: field.armedHere ? Theme.critical : Theme.alpha(wheel.ink, field.lit ? 1 : field.act.enabled ? 0.45 : 0.18)
                strokeWidth: 1
                startX: wheel.px(wheel.outer, field.a0); startY: wheel.py(wheel.outer, field.a0)
                PathArc { x: wheel.px(wheel.outer, field.a1); y: wheel.py(wheel.outer, field.a1); radiusX: wheel.outer; radiusY: wheel.outer; direction: PathArc.Clockwise }
                PathLine { x: wheel.px(wheel.inner, field.a1); y: wheel.py(wheel.inner, field.a1) }
                PathArc { x: wheel.px(wheel.inner, field.a0); y: wheel.py(wheel.inner, field.a0); radiusX: wheel.inner; radiusY: wheel.inner; direction: PathArc.Counterclockwise }
                PathLine { x: wheel.px(wheel.outer, field.a0); y: wheel.py(wheel.outer, field.a0) }
            }
            Column {
                readonly property real mid: (wheel.outer + wheel.inner) / 2 + 2
                x: wheel.px(mid, wheel.angleOf(field.index)) - width / 2
                y: wheel.py(mid, wheel.angleOf(field.index)) - height / 2
                spacing: 1
                readonly property color fg: field.armedHere ? Theme.bg : field.lit ? Theme.bg : field.act.enabled ? Theme.fg : Theme.alpha(Theme.fg, 0.28)
                Txt { anchors.horizontalCenter: parent.horizontalCenter; text: field.act.glyph; color: parent.fg; font.pixelSize: 20 }
                Txt {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: field.armedHere ? "SURE?" : field.act.label.toUpperCase() + (field.act.more ? " ▸" : "")
                    color: parent.fg; font.family: Theme.terminalFont; font.bold: true; font.pixelSize: Theme.fontSmall - 1
                }
                Txt {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: field.act.on
                    text: "ON"; color: field.lit ? Theme.bg : wheel.ink
                    font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall - 2
                }
            }
        }
    }

    Repeater {                                          // the workspace ring, out while Move is chosen
        model: wheel.moving ? wheel.places : 0
        delegate: Shape {
            id: seg
            required property int index
            readonly property bool here: index + 1 === (wheel.win?.ws ?? 0)
            readonly property bool lit: wheel.ringCurrent === index && !here
            readonly property real span: 360 / wheel.places
            readonly property real a0: wheel.ringAngle(index) - span / 2 + 1.2
            readonly property real a1: wheel.ringAngle(index) + span / 2 - 1.2
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                fillColor: seg.lit ? wheel.ink : seg.here ? Theme.alpha(wheel.ink, 0.12) : Theme.alpha(Theme.bg, 0.92)
                strokeColor: Theme.alpha(wheel.ink, seg.lit ? 1 : 0.45); strokeWidth: 1
                startX: wheel.px(wheel.ringOut, seg.a0); startY: wheel.py(wheel.ringOut, seg.a0)
                PathArc { x: wheel.px(wheel.ringOut, seg.a1); y: wheel.py(wheel.ringOut, seg.a1); radiusX: wheel.ringOut; radiusY: wheel.ringOut; direction: PathArc.Clockwise; useLargeArc: seg.span > 180 }
                PathLine { x: wheel.px(wheel.ringIn, seg.a1); y: wheel.py(wheel.ringIn, seg.a1) }
                PathArc { x: wheel.px(wheel.ringIn, seg.a0); y: wheel.py(wheel.ringIn, seg.a0); radiusX: wheel.ringIn; radiusY: wheel.ringIn; direction: PathArc.Counterclockwise; useLargeArc: seg.span > 180 }
                PathLine { x: wheel.px(wheel.ringOut, seg.a0); y: wheel.py(wheel.ringOut, seg.a0) }
            }
            Txt {
                readonly property real mid: (wheel.ringIn + wheel.ringOut) / 2
                x: wheel.px(mid, wheel.ringAngle(seg.index)) - width / 2
                y: wheel.py(mid, wheel.ringAngle(seg.index)) - height / 2
                text: seg.here ? "·" + (seg.index + 1) + "·" : String(seg.index + 1)
                color: seg.lit ? Theme.bg : seg.here ? Theme.alpha(Theme.fg, 0.4) : Theme.fg
                font.family: Theme.terminalFont; font.bold: true; font.pixelSize: Theme.fontNormal
            }
        }
    }

    Rectangle {                                         // the middle: whose menu this is
        anchors.centerIn: parent
        width: (wheel.inner - 5) * 2; height: width; radius: width / 2
        color: Theme.alpha(Theme.bg, 0.96)
        border.width: 1; border.color: Theme.alpha(wheel.ink, 0.6)
        Column {
            anchors.centerIn: parent
            spacing: 0
            Txt {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(implicitWidth, (wheel.inner - 9) * 2); elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
                text: Scan.appName(wheel.win?.app ?? "").toUpperCase(); color: wheel.ink
                font.family: Theme.fontDisplay; font.bold: true; font.pixelSize: Theme.fontSmall - 1
            }
            Txt {
                anchors.horizontalCenter: parent.horizontalCenter
                text: wheel.moving ? "WHERE TO" : "ESC"; color: Theme.fgDim
                font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall - 2
            }
        }
    }

}
