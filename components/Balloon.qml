// Balloon.qml — notification balloon: white-to-#F0F5FA gradient, 1px #8FA6C4 border, a tail toward the tray.
import QtQuick
import qs.config

Item {
    id: root
    property string title: ""
    property string body: ""
    property real tailX: width - 28       // where the tail points, from the left edge
    property bool tailBelow: true
    signal closed()
    implicitWidth: 300
    implicitHeight: card.height + 10

    Rectangle {
        id: card
        width: parent.width
        height: col.implicitHeight + 20
        radius: 6
        border.width: 1; border.color: "#8fa6c4"
        gradient: Gradient {
            GradientStop { position: 0; color: "#ffffff" }
            GradientStop { position: 1; color: "#f0f5fa" }
        }
        Column {
            id: col
            x: 12; y: 10; width: parent.width - 24; spacing: 3
            Text { width: parent.width - 18; textFormat: Text.PlainText; text: root.title; font.bold: true; font.family: Theme.font; font.pixelSize: Theme.fontNormal; color: "#1e1e1e"; elide: Text.ElideRight }
            Text { width: parent.width; textFormat: Text.PlainText; text: root.body; font.family: Theme.font; font.pixelSize: Theme.fontSmall; color: "#3b4654"; wrapMode: Text.WordWrap }
        }
        Text {
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
            anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 6
            text: "✕"; color: closeMouse.containsMouse ? "#c9473e" : "#728395"; font.pixelSize: 11
            MouseArea { id: closeMouse; anchors.fill: parent; anchors.margins: -4; hoverEnabled: true; onClicked: root.closed() }
        }
    }
    Rectangle {                                    // tail: a rotated square sharing the card border
        width: 10; height: 10; rotation: 45
        x: root.tailX - 5
        y: card.height - 5
        color: "#f0f5fa"
        border.width: 1; border.color: "#8fa6c4"
        z: -1
    }
    Rectangle {                                    // hide the tail's inner half so only the point shows
        x: root.tailX - 8; y: card.height - 6; width: 16; height: 5
        color: "#f0f5fa"
    }
}
