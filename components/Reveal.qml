// Reveal.qml — how a surface comes and goes: it glides in from its own side and fades up, and leaves the same way a little
// faster, instead of popping into being. The window stays mapped while it leaves (`shown`), so the way out is seen too.
// The motion takes the preset's family (Config.motionStyle): fluid glides long and soft, snappy is short, mechanical is a
// straight linear move, none is a cut (the retro presets: their desktops never moved). Reduced motion keeps a short fade.
//
//   PanelWindow { visible: rev.shown; Reveal { id: rev; anchors.fill: parent; open: Ui.sidebar; edge: "right"; Box { … } } }
//
// Used as a driver only (no children), it gives `progress`, `dx`, `dy` and `scale` for a surface that moves by itself.
import QtQuick
import qs.config

Item {
    id: root
    property bool open: false
    property string edge: "bottom"                 // where it comes from: right | left | top | bottom | center
    property real distance: 28                     // how far it travels (px); "center" grows from 96 % instead
    property real progress: 0                      // 0 gone … 1 in place
    readonly property bool shown: open || progress > 0.001
    readonly property bool still: Config.motionStyle === "none" || Config.motionDuration <= 0
    readonly property int duration: Config.reducedMotion ? Math.min(110, Math.max(60, Config.motionDuration)) : Math.max(140, Config.motionDuration)
    readonly property real travel: Config.reducedMotion ? 0 : (1 - progress) * distance
    readonly property real dx: edge === "right" ? travel : edge === "left" ? -travel : 0
    readonly property real dy: edge === "bottom" ? travel : edge === "top" ? -travel : 0
    readonly property real scale: edge === "center" && !Config.reducedMotion ? 0.96 + 0.04 * progress : 1
    default property alias content: holder.data

    signal arrived()                               // fully in (focus can be given now)

    function run() {
        anim.stop()
        if (still) { progress = open ? 1 : 0; if (open) arrived(); return }
        anim.from = progress
        anim.to = open ? 1 : 0
        anim.duration = open ? duration : Math.round(duration * 0.65)
        anim.easing.type = !open ? Easing.InCubic : Config.motionStyle === "mechanical" ? Easing.Linear
            : Config.motionStyle === "ritual" ? Easing.OutBack
            : Config.motionStyle === "fluid" ? Easing.OutQuint : Easing.OutCubic
        anim.easing.overshoot = Config.motionStyle === "ritual" ? 1.12 : 1.70158
        anim.start()
    }
    onOpenChanged: run()
    Component.onCompleted: if (open) run()

    NumberAnimation {
        id: anim
        target: root
        property: "progress"
        onFinished: if (root.open) root.arrived()
    }

    Item {
        id: holder
        anchors.fill: parent
        opacity: root.progress
        transform: [
            Translate { x: root.dx; y: root.dy },
            Scale { origin.x: holder.width / 2; origin.y: holder.height / 2; xScale: root.scale; yScale: root.scale }
        ]
    }
}
