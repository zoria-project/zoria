// RingGauge.qml — one number as a ring (the tonal CONTROL, STANDARD): the arc fills with the share, the value sits in the
// middle and the name under it. The ring warms to amber past three quarters and to the critical red past nine tenths, so a
// glance says "fine" or "look" before the number is read.
import QtQuick
import QtQuick.Shapes
import qs.config

Item {
    id: root
    property real value: 0                 // 0..1
    property string text: Math.round(Math.max(0, Math.min(1, value)) * 100) + "%"
    property string label: ""
    property string glyph: ""
    property int size: 62
    property int stroke: Config.arcana ? 3 : 6
    readonly property real share: Math.max(0, Math.min(1, value))
    readonly property color ink: share > 0.9 ? Theme.critical : share > 0.75 ? Theme.amber : Config.arcana ? Theme.fgDim : Theme.accent
    implicitWidth: Math.max(size, caption.implicitWidth)
    implicitHeight: size + 6 + caption.implicitHeight

    Item {
        id: dial
        width: root.size
        height: root.size
        anchors.horizontalCenter: parent.horizontalCenter

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {                                        // the track
                strokeColor: Theme.alpha(Theme.fg, 0.09)
                strokeWidth: root.stroke
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: dial.width / 2; centerY: dial.height / 2
                    radiusX: (dial.width - root.stroke) / 2; radiusY: radiusX
                    startAngle: 0; sweepAngle: 360
                }
            }
            ShapePath {                                        // the share
                strokeColor: root.ink
                strokeWidth: root.stroke
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                PathAngleArc {
                    centerX: dial.width / 2; centerY: dial.height / 2
                    radiusX: (dial.width - root.stroke) / 2; radiusY: radiusX
                    startAngle: -90
                    sweepAngle: Math.max(0.5, 360 * root.share)
                    Behavior on sweepAngle { enabled: !Config.reducedMotion; NumberAnimation { duration: 420; easing.type: Easing.OutCubic } }
                }
            }
        }
        Column {
            anchors.centerIn: parent
            spacing: -2
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: root.glyph !== ""
                textFormat: Text.PlainText
                text: root.glyph
                color: Theme.fgDim
                font.family: Theme.font
                font.pixelSize: 13
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                textFormat: Text.PlainText
                text: root.text
                color: Theme.fg
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
                font.weight: Font.DemiBold
            }
        }
    }
    Text {
        id: caption
        anchors.top: dial.bottom
        anchors.topMargin: 6
        anchors.horizontalCenter: parent.horizontalCenter
        textFormat: Text.PlainText
        text: root.label
        color: Theme.fgDim
        font.family: Theme.font
        font.pixelSize: Theme.fontSmall
    }
}
