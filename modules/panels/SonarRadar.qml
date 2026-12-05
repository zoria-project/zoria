// SonarRadar.qml — SONAR's map as a sonar: this computer in the middle, each program a bearing (a sector of its own,
// named at the rim), each host it talks to a blip on that bearing, as far out as its round trip is long (rings at 1, 10
// and 100 ms; a host with no round trip known sits by its kind: the local network near, the internet far). A blip
// grows with the traffic; a host reached for the first time in the last ten minutes is drawn in the critical ink. A
// sweep goes round while it is shown (not under reduced motion). A click chooses a blip.
import QtQuick
import QtQuick.Shapes
import qs.config
import qs.services
import qs.components

Item {
    id: radar
    implicitHeight: 320
    readonly property real cx: width / 2
    readonly property real cy: height / 2
    readonly property real outer: Math.max(40, Math.min(width, height) / 2 - 22)
    readonly property real inner: 18
    readonly property color ink: Theme.markInk
    readonly property var progs: Sonar.programs
    readonly property real span: 360 / Math.max(1, progs.length)
    // the busiest few carry their names; the chosen and the new ones always do
    readonly property var named: Sonar.hosts.slice().sort((a, b) => (b.rateIn + b.rateOut) - (a.rateIn + a.rateOut)).slice(0, 5).map(h => Sonar.key(h))

    function f(rtt) { return Math.min(1, Math.log(1 + rtt) / Math.log(401)) }                  // 0..400 ms, logarithmic
    function radius(h) {
        const t = h.rtt !== null && h.rtt !== undefined ? f(h.rtt) : h.zone === "lan" ? 0.12 : h.zone === "private" ? 0.4 : 0.72
        return inner + (outer - inner) * t
    }
    function bearing(h) {
        const i = progs.findIndex(p => p.prog === h.prog)
        const mine = Sonar.hostsOf(h.prog)
        const j = mine.findIndex(x => x.ip === h.ip)
        return -90 + i * span + span * (j + 1) / (mine.length + 1)
    }
    function px(r, deg) { return cx + r * Math.cos(deg * Math.PI / 180) }
    function py(r, deg) { return cy + r * Math.sin(deg * Math.PI / 180) }

    // the rings: round trips of 1, 10 and 100 ms, and the rim
    Repeater {
        model: [1, 10, 100]
        delegate: Item {
            required property int modelData
            readonly property real r: radar.inner + (radar.outer - radar.inner) * radar.f(modelData)
            Rectangle {
                x: radar.cx - parent.r; y: radar.cy - parent.r
                width: parent.r * 2; height: width; radius: width / 2
                color: "transparent"; border.width: 1; border.color: Theme.alpha(radar.ink, 0.16)
            }
            Txt { x: radar.cx + 4; y: radar.cy - parent.r + 1; text: parent.modelData + " ms"; color: Theme.alpha(radar.ink, 0.45); font.pixelSize: 9; font.family: Theme.terminalFont }
        }
    }
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Theme.alpha(radar.ink, 0.35); strokeWidth: 1
            strokeStyle: ShapePath.DashLine; dashPattern: [1, 5]
            fillColor: "transparent"
            PathAngleArc { centerX: radar.cx; centerY: radar.cy; radiusX: radar.outer; radiusY: radar.outer; startAngle: 0; sweepAngle: 360 }
        }
    }
    Repeater {                                          // the bearings: a faint line between programs, the name at the rim
        model: radar.progs
        delegate: Item {
            required property var modelData
            required property int index
            readonly property real a0: -90 + index * radar.span
            readonly property real mid: a0 + radar.span / 2
            Rectangle {
                visible: radar.progs.length > 1
                x: radar.cx; y: radar.cy; width: radar.outer; height: 1
                color: Theme.alpha(radar.ink, 0.08)
                transformOrigin: Item.Left
                rotation: parent.a0
            }
            Txt {
                readonly property real r: radar.outer + 10
                x: Math.max(0, Math.min(radar.width - width, radar.px(r, parent.mid) - width / 2))
                y: Math.max(0, Math.min(radar.height - height, radar.py(r, parent.mid) - height / 2))
                text: Theme.tonal ? parent.modelData.prog : parent.modelData.prog.toUpperCase()
                color: parent.modelData.fresh ? Theme.critical : Sonar.program === parent.modelData.prog ? radar.ink : Theme.fgDim
                font.pixelSize: 10; font.family: Theme.terminalFont; font.bold: Sonar.program === parent.modelData.prog
            }
        }
    }
    Item {                                              // the sweep
        id: sweep
        visible: !Config.reducedMotion && Config.motionStyle !== "none"
        anchors.fill: parent
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: "transparent"
                fillColor: Theme.alpha(radar.ink, 0.07)
                startX: radar.cx; startY: radar.cy
                PathAngleArc { centerX: radar.cx; centerY: radar.cy; radiusX: radar.outer; radiusY: radar.outer; startAngle: -40; sweepAngle: 40; moveToStart: false }
                PathLine { x: radar.cx; y: radar.cy }
            }
        }
        Rectangle {
            x: radar.cx; y: radar.cy; width: radar.outer; height: 1
            color: Theme.alpha(radar.ink, 0.7)
            transformOrigin: Item.Left
        }
        RotationAnimator on rotation { from: 0; to: 360; duration: 4000; loops: Animation.Infinite; running: sweep.visible && radar.visible }
    }
    Rectangle {                                         // this computer
        x: radar.cx - 8; y: radar.cy - 8; width: 16; height: 16
        color: "transparent"; border.width: 1; border.color: radar.ink
    }

    Repeater {                                          // the hosts
        model: Sonar.hosts
        delegate: Item {
            id: blip
            required property var modelData
            readonly property var h: modelData
            readonly property bool chosen: Sonar.selected === Sonar.key(h)
            readonly property real r: radar.radius(h)
            readonly property real a: radar.bearing(h)
            readonly property real size: 6 + Math.min(10, Math.log(1 + h.rateIn + h.rateOut) / Math.LN10 * 1.6)
            readonly property color tint: h.new ? Theme.critical : h.zone === "lan" ? Theme.fgDim : radar.ink
            x: radar.px(r, a) - width / 2
            y: radar.py(r, a) - height / 2
            width: 22; height: 22
            z: chosen ? 3 : h.new ? 2 : 1
            Rectangle {
                anchors.centerIn: parent
                width: blip.size; height: width; radius: width / 2
                color: blip.tint
            }
            Rectangle {                                 // the new ones ring
                visible: blip.h.new
                anchors.centerIn: parent
                width: blip.size + 10; height: width; radius: width / 2
                color: "transparent"; border.width: 1; border.color: Theme.alpha(Theme.critical, 0.6)
            }
            Rectangle {                                 // the chosen one is bracketed
                visible: blip.chosen
                anchors.centerIn: parent
                width: blip.size + 12; height: width
                color: "transparent"; border.width: 1; border.color: radar.ink
            }
            Txt {
                visible: blip.chosen || blip.h.new || mouse.containsMouse || radar.named.indexOf(Sonar.key(blip.h)) >= 0
                x: blip.x + blip.width + width > radar.width ? -width - 2 : blip.width
                y: (blip.height - height) / 2
                text: (blip.h.new ? (Theme.tonal ? "new " : "NEW ") : "") + (Sonar.label(blip.h).length > 26 ? Sonar.label(blip.h).slice(0, 25) + "…" : Sonar.label(blip.h))
                color: blip.h.new ? Theme.critical : blip.chosen ? radar.ink : Theme.fgDim
                font.pixelSize: 10; font.family: Theme.terminalFont
            }
            MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; onClicked: Sonar.select(blip.h) }
        }
    }
    Txt {
        visible: Sonar.ready && Sonar.hosts.length === 0
        anchors.centerIn: parent; anchors.verticalCenterOffset: 26
        text: Theme.say("NO CONNECTIONS"); color: Theme.fgFaint; font.pixelSize: Theme.fontSmall
    }
}
