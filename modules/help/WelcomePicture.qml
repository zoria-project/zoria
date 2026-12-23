// WelcomePicture.qml: a picture on the welcome's grid: coarse as a terminal would draw it, and sharp once it is pointed at.
import QtQuick
import qs.config

Item {
    id: root
    required property var tui
    property string file: ""
    property bool hot: false
    signal picked()
    signal taken()
    WelcomeFrame { tui: root.tui; width: root.width; height: root.height; cols: Math.round(root.width / root.tui.cw); rows: Math.round(root.height / root.tui.lh); hot: root.hot }
    Item {
        x: Math.round(root.tui.cw)
        y: Math.round(root.tui.lh * 0.5 + root.tui.cw * 0.5)
        width: root.width - 2 * x
        height: root.height - 2 * y
        clip: true
        Image {
            anchors.fill: parent
            source: root.file !== "" ? "file://" + root.file : ""
            sourceSize.width: 60
            smooth: false
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
        Image {
            anchors.fill: parent
            visible: opacity > 0
            opacity: root.hot && status === Image.Ready ? 1 : 0
            source: root.hot && root.file !== "" ? "file://" + root.file : ""
            sourceSize.width: 640
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            Behavior on opacity { enabled: !Config.reducedMotion; NumberAnimation { duration: 160 } }
        }
    }
    MouseArea { anchors.fill: parent; onClicked: root.picked(); onDoubleClicked: root.taken() }
}
