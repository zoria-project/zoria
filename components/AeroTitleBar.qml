import QtQuick
import QtQuick.Layouts
import qs.config

// AERO owns its window chrome; no other preset uses this component.
Item {
    id: root
    property string title: ""
    property bool maximized: false
    readonly property real fs: Config.frameScaleFactor * Theme.uiScale
    signal moveRequested()
    signal minimizeRequested()
    signal maximizeRequested()
    signal closeRequested()
    implicitHeight: Math.round(34 * fs)

    MouseArea {
        anchors.fill: parent
        onPressed: root.moveRequested()
        onDoubleClicked: root.maximizeRequested()
    }
    Text {
        anchors.left: parent.left; anchors.leftMargin: 6
        anchors.right: controls.left; anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        textFormat: Text.PlainText
        text: root.title
        elide: Text.ElideRight
        color: Theme.lightInk ? Theme.fg : "#152b3c"
        style: Text.Outline
        styleColor: Theme.lightInk ? "#80000000" : "#bfffffff"
        font.family: "Noto Sans"
        font.pixelSize: Math.max(10, Math.round(12 * root.fs))
    }
    Row {
        id: controls
        anchors.right: parent.right
        anchors.top: parent.top
        spacing: 1
        Repeater {
            model: ["minimize", "maximize", "close"]
            Rectangle {
                id: button
                required property string modelData
                readonly property bool closeButton: modelData === "close"
                width: Math.round((closeButton ? 48 : 34) * root.fs)
                height: Math.round(26 * root.fs)
                radius: 3
                border.width: 1
                border.color: closeButton ? "#80382c" : "#5e819b"
                gradient: Gradient {
                    GradientStop { position: 0; color: button.closeButton ? (pointer.containsMouse ? "#f7b08d" : "#dca393") : "#e8f5fe" }
                    GradientStop { position: 0.48; color: button.closeButton ? "#bd5645" : "#c2dcec" }
                    GradientStop { position: 0.49; color: button.closeButton ? "#a63827" : "#8ab3ce" }
                    GradientStop { position: 1; color: pointer.pressed ? "#487b9e" : button.closeButton ? "#ca6950" : pointer.containsMouse ? "#65c8f3" : "#b0cddd" }
                }
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: modelData === "maximize" && root.maximized ? "Restore" : modelData
                Accessible.onPressAction: button.activate()
                function activate() {
                    if (modelData === "close") root.closeRequested()
                    else if (modelData === "minimize") root.minimizeRequested()
                    else root.maximizeRequested()
                }
                Keys.onSpacePressed: activate()
                Keys.onReturnPressed: activate()
                Text {
                    anchors.centerIn: parent
                    text: button.closeButton ? "×" : button.modelData === "minimize" ? "−" : root.maximized ? "❐" : "□"
                    color: button.closeButton ? "white" : "#16364b"
                    font.pixelSize: button.closeButton ? 21 : 18
                    font.bold: true
                }
                Rectangle {
                    anchors.fill: parent; anchors.margins: 3
                    visible: button.activeFocus
                    color: "transparent"; border.color: "white"; border.width: 1
                }
                MouseArea {
                    id: pointer
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: button.activate()
                }
            }
        }
    }
}
