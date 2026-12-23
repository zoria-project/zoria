// GlossButton.qml — gradient button with a glossy top half. Gloss belongs to buttons, bars, orbs and
// title bars only (PRESETS 6.14); do not use it on list rows.
import QtQuick
import qs.config

Item {
    id: root
    property string text: ""
    property color base: "#e6edf6"
    property color ink: "#1e1e1e"
    property bool danger: false        // wide red close style
    property real radius: 3
    readonly property bool hovered: mouse.containsMouse
    signal clicked()
    implicitWidth: Math.max(26, label.implicitWidth + 20)
    implicitHeight: 24

    readonly property color body: danger ? "#c9473e" : base
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        border.width: 1
        border.color: root.hovered ? Config.aeroGlowTint : "#8fa6c4"
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.lighter(root.body, mouse.pressed ? 1.0 : 1.18) }
            GradientStop { position: 0.5; color: Qt.lighter(root.body, mouse.pressed ? 0.92 : 1.05) }
            GradientStop { position: 0.51; color: Qt.darker(root.body, mouse.pressed ? 1.18 : 1.04) }
            GradientStop { position: 1; color: Qt.lighter(root.body, 1.02) }
        }
    }
    Rectangle {                                   // gloss: the top half
        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
        anchors.margins: 1
        height: parent.height / 2 - 1
        radius: Math.max(0, root.radius - 1)
        color: Qt.alpha("white", 0.28 * (0.4 + Config.aeroGloss))
    }
    Rectangle {                                   // blue focus / hover glow
        anchors.fill: parent; anchors.margins: -1
        radius: root.radius + 1
        color: "transparent"
        border.width: 1
        border.color: Qt.alpha(Config.aeroGlowTint, root.hovered ? 0.7 : 0)
        Behavior on border.color { ColorAnimation { duration: 150 } }
    }
    Text {
        id: label
        anchors.centerIn: parent
        textFormat: Text.PlainText
        text: root.text
        color: root.danger ? "white" : root.ink
        font.family: Theme.font
        font.pixelSize: Theme.fontSmall
        style: root.danger ? Text.Outline : Text.Normal
        styleColor: "#80000000"
    }
    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; onClicked: root.clicked() }
}
