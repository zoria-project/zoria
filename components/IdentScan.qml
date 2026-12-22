// IdentScan.qml — your picture (services/Avatar.qml) as the lock screen's scan: points between corner marks, one pass of the
// beam when it is shown (scan()). Without a picture it is your initial. A click chooses another picture. With reduced
// motion there is no beam.
import QtQuick
import qs.config
import qs.services

Item {
    id: root
    property int side: 84
    // whole pixels to a cell, so every point is as big as its place is bright and no row is wider than the next
    readonly property int cell: Math.max(3, Math.round((side - 8) / 36))
    readonly property int cells: Math.floor((side - 8) / cell)
    property real beam: -1
    implicitWidth: side
    implicitHeight: side
    Accessible.role: Accessible.Button
    Accessible.name: "Choose your picture"

    function scan() {
        pass.stop()
        beam = -1
        if (visible && !Config.reducedMotion) pass.start()
    }
    SequentialAnimation {
        id: pass
        NumberAnimation { target: root; property: "beam"; from: 0; to: root.cells; duration: 620 }
        ScriptAction { script: root.beam = -1 }
    }

    Brackets { arm: Math.round(root.side / 9); inset: 0 }
    Item {                                      // drawn off the screen: only its points are shown
        id: face
        width: 136; height: 136
        Image {
            id: picture
            anchors.fill: parent
            source: Avatar.source
            sourceSize: Qt.size(272, 272)
            fillMode: Image.PreserveAspectCrop
            autoTransform: true
            asynchronous: true
        }
        Text {
            anchors.centerIn: parent
            visible: picture.status !== Image.Ready
            text: Avatar.initial
            color: "white"
            font.family: Theme.fontDisplay
            font.pixelSize: 120
            font.weight: Font.DemiBold
        }
    }
    ShaderEffectSource { id: seen; sourceItem: face; hideSource: true; visible: false }
    ShaderEffect {
        id: points
        width: root.cells * root.cell
        height: width
        x: Math.round((root.side - width) / 2)
        y: x
        property var source: seen
        property color ink: mouse.containsMouse ? Theme.accent : Theme.fg
        property color faint: Theme.fgFaint
        property real cells: root.cells
        property real beam: root.beam
        fragmentShader: "face-points.frag.qsb"
    }
    Rectangle {
        visible: root.beam >= 0
        x: -4; width: root.side + 8; height: 1
        y: points.y + root.beam / root.cells * points.height
        color: Theme.fg
    }
    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Avatar.pick() }
}
