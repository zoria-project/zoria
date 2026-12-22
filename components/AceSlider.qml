// AceSlider.qml — a slider drawn as one of the aces (Config.arcana): "sword" for the sound, the blade fills from the hilt to
// the point; "wand" for the light, a sun travels along the staff. Used like PillSlider: drag, click or scroll; the icon mutes.
import QtQuick
import qs.config
import "arcana.js" as Arcana

Item {
    id: root
    property string ace: "sword"
    property real value: 0                  // 0..1
    property string glyph: ""
    property bool muted: false
    property real step: 0.05
    property string label: ""               // for the screen reader
    signal moved(real value)
    signal glyphClicked()
    readonly property real share: Math.max(0, Math.min(1, value))
    readonly property real from: ace === "sword" ? Arcana.HILT : 4
    readonly property real run: Math.max(1, track.width - from - (ace === "sword" ? 3 : 16))
    readonly property real mark: from + run * share
    readonly property color fillInk: muted ? Theme.fgFaint : Qt.tint(Theme.surface, Theme.alpha(Theme.fg, 0.74))
    implicitWidth: 240
    implicitHeight: 44
    Accessible.role: Accessible.Slider
    Accessible.name: label

    Text {
        id: icon
        width: 34
        anchors.verticalCenter: parent.verticalCenter
        horizontalAlignment: Text.AlignLeft
        textFormat: Text.PlainText
        text: root.glyph
        color: root.muted ? Theme.fgFaint : iconMouse.containsMouse ? Theme.fg : Theme.fgDim
        font.family: Theme.font
        font.pixelSize: 18
        MouseArea {                                        // the icon: mute
            id: iconMouse
            anchors.fill: parent
            anchors.margins: -8
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.glyphClicked()
            onWheel: ev => drag.nudge(ev)
        }
    }
    Item {
        id: track
        anchors.left: icon.right
        anchors.right: percent.left
        anchors.rightMargin: 8
        height: 44
        anchors.verticalCenter: parent.verticalCenter
        ArcanaPlate { id: inks; visible: false }
        Image {
            anchors.fill: parent
            source: track.width < 60 ? "" : root.ace === "sword" ? Arcana.sword(Math.round(track.width), inks.inks) : Arcana.wand(Math.round(track.width), inks.inks)
            sourceSize.width: Math.round(track.width) * 2
            sourceSize.height: 88
        }
        Item {                                             // the blade filled as far as the value, cut to its point
            visible: root.ace === "sword"
            x: root.from + 0.5
            y: 16.5
            width: Math.max(0, root.mark - x)
            height: 11
            clip: true
            Rectangle { width: Math.max(0, track.width - 21 - parent.x); height: parent.height; color: root.fillInk }
            Rectangle {                                    // the point: a square on its corner, squeezed to the blade's angle
                x: track.width - 21 - parent.x - width / 2
                y: (parent.height - height) / 2
                width: 7.8; height: 7.8
                color: root.fillInk
                transform: [ Rotation { origin.x: 3.9; origin.y: 3.9; angle: 45 }, Scale { origin.x: 3.9; origin.y: 3.9; xScale: 3.5 } ]
                antialiasing: true
            }
            Rectangle { y: 5; width: Math.max(0, track.width - 24 - parent.x); height: 1; color: Theme.alpha(Theme.surface, 0.55) }      // the fuller
        }
        Item {                                             // how far
            visible: root.ace === "sword"
            x: root.mark
            Rectangle { x: -1; y: 10; width: 2; height: 24; color: root.muted ? Theme.fgDim : Theme.accent }
            Rectangle { x: -3.5; y: 5; width: 7; height: 7; rotation: 45; antialiasing: true; color: root.muted ? Theme.fgDim : Theme.accent }
        }
        Rectangle { visible: root.ace === "wand"; x: 4; y: 21; width: Math.max(0, root.mark - 4); height: 2; color: Theme.amber }
        ArcanaPlate { visible: root.ace === "wand"; card: root.ace === "wand" ? "sunburst" : ""; width: 34; height: 34; x: root.mark - 17; y: 5 }
        MouseArea {
            id: drag
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            function set(x) { root.moved(Math.max(0, Math.min(1, (x - root.from) / root.run))) }
            function nudge(ev) { root.moved(Math.max(0, Math.min(1, root.share + (ev.angleDelta.y > 0 ? root.step : -root.step)))) }
            preventStealing: true
            onPressed: ev => set(ev.x)
            onPositionChanged: ev => { if (pressed) set(ev.x) }
            onWheel: ev => nudge(ev)
        }
    }
    Text {
        id: percent
        font.features: ({ "tnum": 1 })                     // digits of one width: numbers that change stay still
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
