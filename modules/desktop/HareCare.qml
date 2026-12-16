// The card shares the desktop hare's save, timer and animation.
import QtQuick
import qs.config
import qs.components
import "hare.js" as Pet

Rectangle {
    id: card
    required property var pet
    signal care(string action)
    signal dismissed()
    implicitWidth: 302
    signal moveRequested()
    signal hideRequested()
    implicitHeight: 246
    color: Theme.bg
    border.color: Theme.lineDim
    radius: 16
    Txt {
        x: 16; y: 12; width: parent.width - 60; height: 23
        text: "White Rabbit  ·  " + Pet.mood(card.pet)
        font.pixelSize: 16; font.bold: true; elide: Text.ElideRight
    }
    Txt {
        x: 16; y: 36; height: 19
        text: "Day " + (1 + Math.floor((card.pet.time - card.pet.born) / 86400000)) + "     ♥ " + card.pet.bond
        font.pixelSize: 13; color: Theme.accent
    }
    Txt {
        anchors.right: parent.right; anchors.rightMargin: 8; y: 8
        width: 32; height: 32; text: "×"; font.pixelSize: 22
        horizontalAlignment: Text.AlignHCenter
        MouseArea {
            anchors.fill: parent; cursorShape: Qt.PointingHandCursor
            Accessible.role: Accessible.Button; Accessible.name: "Close care card"
            Accessible.onPressAction: card.dismissed()
            onClicked: card.dismissed()
        }
    }
    Column {
        x: 16; y: 64; spacing: 6
        Repeater {
            model: [
                ["Food", "food", "Carrot", "feed", "#ffa361"],
                ["Joy", "joy", "Play", "play", "#f787a9"],
                ["Coat", "clean", "Brush", "wash", "#71cdbd"],
                ["Energy", "energy", card.pet.sleeping ? "Wake" : "Nap", "sleep", "#97a8ff"]
            ]
            delegate: Item {
                id: row
                required property var modelData
                readonly property real level: card.pet[modelData[1]]
                width: card.width - 32; height: 27
                Txt { text: row.modelData[0]; font.pixelSize: 13; height: parent.height }
                Rectangle {
                    x: 60; width: parent.width - 178; height: 7; radius: 4
                    anchors.verticalCenter: parent.verticalCenter; color: Theme.bgRaised
                    Rectangle {
                        width: parent.width * row.level / 100; height: parent.height
                        color: row.modelData[4]; radius: 4
                    }
                }
                Txt {
                    anchors.right: button.left; anchors.rightMargin: 10
                    text: Math.round(row.level) + "%"; height: parent.height; font.pixelSize: 12
                }
                Rectangle {
                    id: button
                    anchors.right: parent.right; width: 68; height: parent.height; radius: 9
                    color: mouse.containsMouse ? Theme.accent : Theme.bgRaised
                    opacity: enabled ? 1 : 0.45
                    enabled: row.modelData[3] === "sleep" ? (card.pet.sleeping || row.level < 100)
                        : !card.pet.sleeping && (row.modelData[3] === "play"
                            ? card.pet.energy >= 10 && card.pet.food >= 5 : row.level < 100)
                    Txt {
                        anchors.centerIn: parent; text: row.modelData[2]; font.pixelSize: 13
                        color: mouse.containsMouse ? Theme.onAccent : Theme.fg
                    }
                    MouseArea {
                        id: mouse
                        anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                        Accessible.role: Accessible.Button; Accessible.name: row.modelData[2]
                        Accessible.onPressAction: card.care(row.modelData[3])
                        onClicked: card.care(row.modelData[3])
                    }
                }
            }
        }
    }
    Row {
        x: 16; y: 205; spacing: 8
        Repeater {
            model: ["Move to other side", "Hide rabbit"]
            delegate: Rectangle {
                required property int index
                required property string modelData
                width: index === 0 ? 158 : 104
                height: 28; radius: 9
                color: area.containsMouse ? Theme.accent : Theme.bgRaised
                Txt {
                    anchors.centerIn: parent
                    text: parent.modelData; font.pixelSize: 12
                    color: area.containsMouse ? Theme.onAccent : Theme.fg
                }
                MouseArea {
                    id: area
                    anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                    Accessible.role: Accessible.Button; Accessible.name: parent.modelData
                    Accessible.onPressAction: activate()
                    onClicked: activate()
                    function activate() { if (parent.index === 0) card.moveRequested(); else card.hideRequested() }
                }
            }
        }
    }
}
