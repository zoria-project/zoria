// Artwork coordinates from tools/assets/scenes.hpp. Match the centred PreserveAspectCrop.
import QtQuick

Item {
    id: layer
    required property string picture
    required property bool animate
    readonly property string scene: /^(vesper|ashen|lantern)-supper(-quiet)?\.png$/.test(picture) ? "candles"
        : /^(standard|warden|carbon)-servers(-quiet)?\.png$/.test(picture) ? "servers"
        : /^(ghost|abyssal|tungsten)-neon(-quiet)?\.png$/.test(picture) ? "neon" : ""
    readonly property real unit: Math.max(width/320, height/180)
    property int tick: 0
    visible: animate && scene !== ""
    clip: true
    Timer {
        running: layer.visible
        interval: layer.scene === "candles" ? 160 : 360
        repeat: true
        onTriggered: layer.tick = (layer.tick + 1) % 65536
    }
    Item {
        width: 320; height: 180
        scale: layer.unit
        anchors.centerIn: parent
        Repeater {
            // Centre wick is two pixels higher than the outside pair.
            model: layer.scene === "candles" ? [97,103,109,211,217,223] : []
            delegate: Item {
                id: wick
                required property int index
                required property int modelData
                x: modelData; y: index%3 === 1 ? 131 : 133
                readonly property real heat: .5 + .31*Math.sin(layer.tick*(.73+index*.06)+index*4)
                    + .19*Math.cos(layer.tick*1.73+index*2)
                Rectangle {
                    x: -5; y: -3; width: 11; height: 10
                    color: Qt.rgba(1,.59,.20,.016 + .044*wick.heat)
                }
                Rectangle {
                    x: -3; y: -1; width: 7; height: 7
                    color: Qt.rgba(1,.69,.28,.03 + .09*wick.heat)
                }
                Rectangle {
                    x: wick.heat > .78 ? (wick.index%2 ? -1 : 1) : 0
                    y: wick.heat > .66 ? -1 : 0
                    width: 1; height: 1; color: Qt.rgba(1,.75,.39,wick.heat)
                }
                Rectangle {
                    y: 1; width: 1; height: 3
                    color: Qt.rgba(1,.98,.84,wick.heat*.86)
                }
            }
        }
        Repeater {
            model: layer.scene === "servers" ? [[49,43],[76,56],[103,39],[230,61],[257,53],[49,66],[103,57],[230,48]]
                : layer.scene === "neon" ? [[43,56,30,9],[247,30,23,10],[246,96,27,9]] : []
            delegate: Rectangle {
                required property var modelData
                required property int index
                x: modelData[0]; y: modelData[1]
                width: modelData[2] || 1; height: modelData[3] || 1
                color: Qt.rgba(.035,.035,.082, layer.scene === "servers" ? ((layer.tick+index*7)%(5+index)<2 ? .72 : 0)
                    : ((layer.tick+index*13)%(19+index*3) === 0 ? .19 : 0))
            }
        }
    }
}
