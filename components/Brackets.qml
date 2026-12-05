// Brackets.qml — HUD corner marks. Fills its parent.
import QtQuick
import qs.config

Item {
    id: root
    anchors.fill: parent
    property color color: Theme.bracketInk.a > 0 ? Theme.bracketInk : Theme.fg
    property int arm: Theme.bracket
    property int thickness: Theme.bracketThickness
    property int inset: -1 // slightly outside the frame so the corners stick out

    Repeater {
        model: [
            { x: 0, y: 0, sx: 1, sy: 1 },
            { x: 1, y: 0, sx: -1, sy: 1 },
            { x: 0, y: 1, sx: 1, sy: -1 },
            { x: 1, y: 1, sx: -1, sy: -1 }
        ]
        Item {
            required property var modelData
            x: modelData.x === 0 ? root.inset : root.width - root.arm - root.inset
            y: modelData.y === 0 ? root.inset : root.height - root.arm - root.inset
            width: root.arm
            height: root.arm

            Rectangle {
                width: root.arm; height: root.thickness; color: root.color
                y: modelData.sy > 0 ? 0 : root.arm - root.thickness
            }
            Rectangle {
                width: root.thickness; height: root.arm; color: root.color
                x: modelData.sx > 0 ? 0 : root.arm - root.thickness
            }
        }
    }
}
