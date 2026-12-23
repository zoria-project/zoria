// PillSlider.qml — a thick rounded slider with its icon inside the filled part (the tonal CONTROL, STANDARD). A big target
// the hand finds without aiming; the icon is the mute switch, the number sits outside the track where it stays readable.
// Drag, click or scroll. The wheel moves it in steps.
import QtQuick
import qs.config

Item {
    id: root
    property real value: 0                  // 0..1
    property string glyph: ""
    property bool muted: false
    property real step: 0.05
    property string label: ""               // for the screen reader
    signal moved(real value)
    signal glyphClicked()
    readonly property real share: isFinite(value) ? Math.max(0, Math.min(1, value)) : 0
    implicitWidth: 240
    implicitHeight: 34
    Accessible.role: Accessible.Slider
    Accessible.name: label

    Rectangle {
        id: track
        anchors.left: parent.left
        anchors.right: percent.left
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        height: root.height
        radius: height / 2
        color: Theme.alpha(Theme.fg, 0.08)

        Rectangle {
            id: fill
            height: parent.height
            radius: height / 2
            width: Math.min(parent.width, Math.max(height, root.share * parent.width))
            color: root.muted ? Theme.alpha(Theme.fg, 0.22) : Theme.accent
            Behavior on width { enabled: !drag.pressed && !Config.reducedMotion; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
            Behavior on color { ColorAnimation { duration: 140 } }
        }
        Text {
            id: icon
            x: Math.round((track.height - width) / 2) + 2
            anchors.verticalCenter: parent.verticalCenter
            textFormat: Text.PlainText
            text: root.glyph
            color: root.muted ? Theme.fg : Theme.onAccent
            font.family: Theme.font
            font.pixelSize: 17
        }
        MouseArea {
            id: drag
            anchors.fill: parent
            anchors.leftMargin: track.height
            preventStealing: true
            cursorShape: Qt.PointingHandCursor
            function set(x) {                              // what is right of the icon is the whole of it: beside the icon is nothing
                const at = (x + track.height) / Math.max(1, track.width), first = track.height / Math.max(1, track.width)
                root.moved(at <= first + 0.02 ? 0 : Math.max(0, Math.min(1, at)))
            }
            onPressed: ev => set(ev.x)
            onPositionChanged: ev => { if (pressed) set(ev.x) }
            onWheel: ev => root.moved(Math.max(0, Math.min(1, root.share + (ev.angleDelta.y > 0 ? root.step : -root.step))))
        }
        MouseArea {                                        // the icon: mute
            width: track.height
            height: track.height
            cursorShape: Qt.PointingHandCursor
            onClicked: root.glyphClicked()
            onWheel: ev => root.moved(Math.max(0, Math.min(1, root.share + (ev.angleDelta.y > 0 ? root.step : -root.step))))
        }
    }
    Text {
        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
        id: percent
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: 38
        horizontalAlignment: Text.AlignRight
        textFormat: Text.PlainText
        text: root.muted ? "off" : Math.round(root.share * 100) + "%"
        color: root.muted ? Theme.fgFaint : Theme.fgDim
        font.family: Theme.font
        font.pixelSize: Theme.fontSmall
        font.weight: Font.Medium
    }
}
