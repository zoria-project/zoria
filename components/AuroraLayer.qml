// AuroraLayer.qml — slow ribbons of aurora colour over the desktop (PRESETS 8.9): three soft curtains that drift and sway,
// one pass of blur over all of them. One drift takes 60 s at speed 1. Reduced motion holds them still. They sit on the desktop
// layer, behind every window, and are faint: the wallpaper carries the picture, the ribbons only move it.
import QtQuick
import QtQuick.Effects
import qs.config

Item {
    id: root
    property color a: Config.auroraA
    property color b: Config.auroraB
    property real strength: 0.34
    property real speed: Config.auroraSpeed
    readonly property bool moving: !Config.reducedMotion && visible
    enabled: false
    clip: true
    opacity: strength

    Item {
        id: curtains
        anchors.fill: parent
        layer.enabled: true
        layer.effect: MultiEffect { blurEnabled: true; blur: 1.0; blurMax: 64; saturation: 0.1 }

        component Ribbon: Rectangle {
            id: ribbon
            required property color tint
            property real phase: 0                    // 0..1 of the drift
            property real baseX: 0.3
            property real sway: 0.18
            property int period: 60000
            width: Math.max(220, root.width * 0.22)
            height: root.height * 1.5
            y: -root.height * 0.25
            x: root.width * (baseX + sway * Math.sin(phase * 2 * Math.PI)) - width / 2
            rotation: -18 + 10 * Math.sin(phase * 2 * Math.PI + 1.3)
            transformOrigin: Item.Center
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 0.5; color: ribbon.tint }
                GradientStop { position: 1.0; color: "transparent" }
            }
            NumberAnimation on phase {
                from: 0; to: 1
                duration: Math.round(ribbon.period / Math.max(0.1, root.speed))
                loops: Animation.Infinite
                running: root.moving
            }
        }
        Ribbon { tint: root.a; baseX: 0.28; sway: 0.16; period: 60000; phase: 0.1 }
        Ribbon { tint: root.b; baseX: 0.55; sway: 0.2; period: 72000; phase: 0.45; width: Math.max(260, root.width * 0.28) }
        Ribbon { tint: root.a; baseX: 0.8; sway: 0.12; period: 54000; phase: 0.7 }
    }
}
