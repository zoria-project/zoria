// AudioHud.qml — big radial sci-fi analyser on the desktop layer (under windows,
// above the wallpaper). Fully click-through. Shows only while music plays.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Quickshell.screens[0]

    // no anchors -> the compositor centers the surface
    exclusionMode: ExclusionMode.Ignore
    implicitWidth: Config.visualizerSize
    implicitHeight: Config.visualizerSize + 90
    color: "transparent"
    mask: Region {}
    visible: Config.visualizerDesktop && Cava.active && fade.opacity > 0.01

    WlrLayershell.namespace: "zoria-visualizer"
    WlrLayershell.layer: WlrLayer.Bottom

    Item {
        id: fade
        anchors.fill: parent
        opacity: Cava.active && Cava.values.length > 0 ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 400 } }

        SpectrumRing {
            id: ring
            width: Config.visualizerSize
            height: Config.visualizerSize
            visible: Config.visualizerStyle === "radial"
        }
        SpectrumBars {
            width: Config.visualizerSize
            height: Config.visualizerSize * 0.58
            anchors.verticalCenter: ring.verticalCenter
            visible: Config.visualizerStyle !== "radial"
            bars: Math.max(40, Math.floor(width / 12))
            gain: 1.35
        }

        // HUD corner frame that flashes on bass hits
        Item {
            width: Config.visualizerSize
            height: Config.visualizerSize
            Brackets {
                arm: 28
                thickness: Cava.hit ? 3 : 1
                inset: 12
                color: Theme.fg
                opacity: 0.35 + Cava.bass * 0.65
            }
        }

        Text {
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
            x: 20; y: 16
            textFormat: Text.PlainText
            text: "AUDIO//LINK  FFT" + Cava.values.length
            color: Theme.fgDim
            font.family: Theme.fontDisplay
            font.pixelSize: 14
        }
        Text {
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
            anchors.right: ring.right
            anchors.rightMargin: 20
            y: 16
            textFormat: Text.PlainText
            text: "SIG " + String(Math.round(Cava.energy * 999)).padStart(3, "0") + (Cava.hit ? "  ▲" : "   ")
            color: Cava.hit ? Theme.fg : Theme.fgDim
            font.family: Theme.fontDisplay
            font.pixelSize: 14
        }

        Column {
            anchors.top: ring.bottom
            anchors.horizontalCenter: ring.horizontalCenter
            spacing: 2
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                textFormat: Text.PlainText
                text: Media.title.toUpperCase()
                width: Math.min(implicitWidth, ring.width * 1.6)
                elide: Text.ElideRight
                color: Theme.fg
                font.family: Theme.fontDisplay
                font.pixelSize: 22
                style: Text.Outline
                styleColor: Theme.bg
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                textFormat: Text.PlainText
                text: Media.artist
                width: Math.min(implicitWidth, ring.width * 1.6)
                elide: Text.ElideRight
                color: Theme.fgDim
                font.family: Theme.font
                font.pixelSize: Theme.fontNormal
                style: Text.Outline
                styleColor: Theme.bg
            }
        }
    }
}
