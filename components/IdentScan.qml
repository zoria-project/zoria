// IdentScan.qml — your picture (services/Avatar.qml) as the lock screen's scan: points between corner marks, one pass of the
// beam when it is shown (scan()). Without a picture it is your initial. A click chooses another picture. With reduced
// motion there is no beam.
import QtQuick
import QtQuick.Window
import qs.config
import qs.services

Item {
    id: root
    property int side: 84
    // a point is one pixel of the screen (two on a screen drawn at twice the size): larger ones smear a face this small
    readonly property real cell: Math.max(1, Math.round(Screen.devicePixelRatio)) / Screen.devicePixelRatio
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
        width: root.side; height: root.side
        Image {
            id: picture
            anchors.fill: parent
            source: Avatar.source
            sourceSize: Qt.size(root.cells, root.cells)     // no larger than it is drawn: made small well, once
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
            font.pixelSize: root.side * 0.88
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
