// Osd.qml — volume and brightness OSD above the dock.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]

    anchors.bottom: true
    margins.bottom: Config.dockIconSize + 70
    exclusionMode: ExclusionMode.Ignore
    implicitWidth: Theme.tonal ? 360 : 380
    implicitHeight: Theme.tonal ? 76 : 48
    color: "transparent"
    property bool shown: false
    visible: rev.shown                       // stays while it sinks away
    Reveal { id: rev; open: root.shown; edge: "bottom"; distance: 14 }

    BackgroundEffect.blurRegion: Theme.aeroBar ? osdGlass.blurRegion : null
    WlrLayershell.namespace: "zoria-osd"
    WlrLayershell.layer: WlrLayer.Overlay

    property string kind: "volume"   // volume | brightness
    property bool armed: false        // no OSD while the shell starts up
    property real lastBrightness: -1
    Timer { interval: 2500; running: true; onTriggered: { root.armed = true; root.lastBrightness = Display.brightness } }
    Timer { id: hide; interval: 1400; onTriggered: root.shown = false }

    function show(k) {
        if (!armed || !Config.osdEnabled) return
        kind = k
        shown = true
        hide.restart()
    }

    Connections {
        target: Audio
        function onVolumeChanged() { root.show("volume") }
        function onMutedChanged() { root.show("volume") }
    }
    Connections {
        target: Display
        function onBrightnessChanged() {
            if (Math.abs(Display.brightness - root.lastBrightness) > 0.005 && root.lastBrightness >= 0) root.show("brightness")
            root.lastBrightness = Display.brightness
        }
    }

    GlassSurface {
        id: osdGlass
        anchors.fill: parent
        visible: Theme.aeroBar
        radius: 10
    }
    // tonal (STANDARD): a floating pill, the level as a thick rounded bar, its glyph changing with the level
    Rectangle {
        id: pill
        visible: Theme.tonal && !Theme.aeroBar
        anchors.fill: parent
        anchors.margins: 16
        opacity: rev.progress
        transform: Translate { y: rev.dy }
        radius: height / 2
        color: Theme.glassOverlay
        border.width: 1
        border.color: Theme.alpha(Theme.fg, 0.06)
        readonly property real level: root.kind === "brightness" ? Display.brightness : (Audio.muted ? 0 : Audio.volume)
        ShadowRings { z: -2; visible: Theme.shadowBlur > 0; radius: pill.radius; blur: Theme.shadowBlur; dy: Theme.shadowDy; color: Theme.shadowColor }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            spacing: 12
            Text {
                text: root.kind === "brightness" ? Theme.g(0xF00E0)
                    : Audio.muted || Audio.volume <= 0 ? Theme.g(0xF0581) : Audio.volume < 0.34 ? Theme.g(0xF057F) : Audio.volume < 0.67 ? Theme.g(0xF0580) : Theme.g(0xF057E)
                color: Theme.fg
                font.family: Theme.font
                font.pixelSize: 20
            }
            Rectangle {
                Layout.fillWidth: true
                height: 8
                radius: 4
                color: Theme.alpha(Theme.fg, 0.1)
                Rectangle {
                    height: parent.height
                    radius: parent.radius
                    width: parent.width * Math.max(0, Math.min(1, pill.level))
                    color: Audio.muted && root.kind !== "brightness" ? Theme.fgFaint : Theme.accent
                    Behavior on width { enabled: !Config.reducedMotion; NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                }
            }
            Text {
                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                Layout.preferredWidth: 38
                horizontalAlignment: Text.AlignRight
                textFormat: Text.PlainText
                text: root.kind !== "brightness" && Audio.muted ? "off" : Math.round(pill.level * 100) + "%"
                color: Theme.fgDim
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
                font.weight: Font.DemiBold
            }
        }
    }
    Box {
        anchors.fill: parent
        visible: !Theme.tonal || Theme.aeroBar
        opacity: rev.progress
        transform: Translate { y: rev.dy }
        brackets: !Theme.aeroBar
        bare: Theme.aeroBar
        shadowEnabled: !Theme.aeroBar
        color: Theme.aeroBar ? "transparent" : Theme.glassOverlay
        border.color: Theme.aeroBar ? "transparent" : Theme.line

        RowLayout {
            anchors.fill: parent
            anchors.margins: Theme.pad
            spacing: 10
            Txt {
                Layout.preferredWidth: Theme.plain ? Theme.px(80) : 44
                text: root.kind === "brightness" ? Theme.say("DISP") : Audio.muted ? (Theme.plain ? "Muted" : "MUTE") : Theme.say("VOL")
                font.bold: true
                color: Theme.barInk
                style: Theme.aeroBar ? Text.Outline : Text.Normal
                styleColor: "#66000000"
            }
            AsciiBar {
                Layout.fillWidth: true
                value: root.kind === "brightness" ? Display.brightness : (Audio.muted ? 0 : Audio.volume)
                nerdIcon: root.kind === "brightness" ? "󰃠" : "󰕾"
                cells: 24
                font.pixelSize: Theme.fontNormal
            }
            Txt {
                text: Math.round((root.kind === "brightness" ? Display.brightness : Audio.volume) * 100) + "%"
                font.bold: true
                color: Theme.barInk
                style: Theme.aeroBar ? Text.Outline : Text.Normal
                styleColor: "#66000000"
            }
        }
    }
}
