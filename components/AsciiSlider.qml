// AsciiSlider.qml — interactive global slider. ASCII, blocks and Nerd Font
// battery styles share the same behaviour and hit target.
// Click/drag to set, scroll to step.
import QtQuick
import qs.config

Item {
    id: root
    property string label: ""
    property string nerdIcon: "󰓅"
    property real value: 0          // 0..1
    property int cells: 24
    property bool autoCells: false
    property bool muted: false
    property real step: 0.05
    signal moved(real value)
    signal labelClicked()

    implicitWidth: 320
    implicitHeight: Math.max(24, Theme.fontNormal + 10)
    readonly property bool smooth: Config.meterStyle === "smooth"
    readonly property bool graphical: smooth || (Config.meterStyle === "blocks" && Config.surfaceStyle !== "hud")
    readonly property real fraction: Math.max(0, Math.min(1, value))
    TextMetrics { id: longest; font.family: Theme.font; font.pixelSize: Theme.fontSmall; font.bold: true; text: "Brightness" }     // one room for every name, so that the bars line up
    TextMetrics { id: glyph; font.family: Theme.terminalFont; font.pixelSize: Theme.fontNormal; text: "M" }

    Row {
        id: row
        width: parent.width
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8

        Text {
            id: lbl
            width: Theme.plain ? Math.ceil(longest.advanceWidth) + 6 : 44
            elide: Text.ElideRight
            textFormat: Text.PlainText
            text: Theme.say(root.label)
            color: labelMouse.containsMouse ? Theme.fg : Theme.fgDim
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            font.bold: true
            anchors.verticalCenter: parent.verticalCenter
            MouseArea {
                id: labelMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.labelClicked()
            }
        }

        Text {
            id: bar
            width: Math.max(1, root.width - lbl.width - percent.width - 16)
            height: root.implicitHeight
            verticalAlignment: Text.AlignVCenter
            clip: true
            readonly property int fittingCells: Math.max(0, Math.floor(width / Math.max(1, glyph.advanceWidth)) - 3)
            readonly property int actualCells: root.autoCells ? fittingCells : Math.min(root.cells, fittingCells)
            readonly property int filled: Math.round(root.fraction * actualCells)
            textFormat: Text.PlainText
            text: root.graphical ? "" : Config.meterStyle === "nerd"
                ? root.nerdIcon + " " + "━".repeat(filled) + "╺".repeat(actualCells - filled)
                : Config.meterStyle === "blocks"
                    ? "▐" + "█".repeat(filled) + "░".repeat(actualCells - filled) + "▌"
                    : "[" + "|".repeat(filled) + "·".repeat(actualCells - filled) + "]"
            color: root.muted ? Theme.fgFaint : Config.liveGreen ? Theme.live : Theme.fg
            font.family: Theme.terminalFont
            font.pixelSize: Theme.fontNormal
            anchors.verticalCenter: parent.verticalCenter

            // smooth: a gloss meter with a glossy thumb
            GlossMeter {
                visible: root.smooth
                anchors.verticalCenter: parent.verticalCenter
                x: 7; width: Math.max(1, parent.width - 14); height: 12
                value: root.fraction
                fill: root.muted ? Theme.fgFaint : Theme.meterInk
                Rectangle {
                    x: root.fraction * (parent.width - 2) - width / 2 + 1
                    anchors.verticalCenter: parent.verticalCenter
                    width: 14; height: 20; radius: 4
                    border.width: 1; border.color: Theme.aeroBar ? "#6f87a6" : Theme.lightInk ? Theme.bg : Theme.fgFaint
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#ffffff" }
                        GradientStop { position: 0.5; color: "#e3ebf4" }
                        GradientStop { position: 0.51; color: "#cbd8e6" }
                        GradientStop { position: 1; color: "#eef3f8" }
                    }
                }
            }
            Rectangle {
                visible: root.graphical && !root.smooth
                anchors.verticalCenter: parent.verticalCenter
                x: 7; width: Math.max(1, parent.width - 14)
                height: Config.surfaceStyle === "glass" ? 8 : 5
                radius: Config.surfaceStyle === "bevel" ? 0 : height / 2
                color: Theme.bgRaised
                Rectangle {
                    width: parent.width * root.fraction; height: parent.height; radius: parent.radius
                    color: root.muted ? Theme.fgFaint : Theme.live
                }
                Rectangle {
                    x: root.fraction * parent.width - width / 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: Config.surfaceStyle === "bevel" ? 12 : 14
                    height: 18
                    radius: Config.surfaceStyle === "bevel" ? 0 : 5
                    color: barMouse.pressed ? Theme.accent : Theme.fg
                    border.width: 1; border.color: Theme.lineDim
                }
            }

            MouseArea {
                id: barMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                function apply(x) {
                    root.moved(Math.max(0, Math.min(1, root.graphical ? (x - 7) / Math.max(1, bar.width - 14) : x / Math.max(1, bar.width))))
                }
                onPressed: ev => apply(ev.x)
                onPositionChanged: ev => { if (pressed) apply(ev.x) }
                onWheel: ev => root.moved(Math.max(0, Math.min(1, root.value + (ev.angleDelta.y > 0 ? root.step : -root.step))))
            }
        }

        Text {
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
            id: percent
            width: Math.max(44, implicitWidth)
            textFormat: Text.PlainText
            text: root.muted ? "mute" : Math.round(root.value * 100) + "%"
            color: Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            font.bold: true
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
