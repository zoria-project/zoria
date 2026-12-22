// HareRack.qml — one row of the rabbit's wardrobe (Burrow.qml): what there is for its head, or its back. A file of its own,
// for a running shell does not see a type added inside a file it has already read (a Qt fault).
import QtQuick
import qs.components
import qs.config
import qs.services

Flow {
    id: rack
    property var pieces: []
    property string worn: ""
    property string key: ""
    spacing: 16
    Repeater {
        model: rack.pieces
        Txt {
            id: piece
            required property string modelData
            readonly property bool on: rack.worn === modelData
            function pick() { Settings.setConfig(rack.key, modelData) }
            text: modelData
            height: 24
            color: area.containsMouse || activeFocus ? "#ffffff" : "#f3e9d2"
            font.pixelSize: 13
            font.underline: activeFocus && !on
            opacity: on || activeFocus || area.containsMouse ? 1 : 0.65
            activeFocusOnTab: true
            Keys.onReturnPressed: pick()
            Keys.onSpacePressed: pick()
            Accessible.role: Accessible.RadioButton
            Accessible.name: text
            Accessible.checked: on
            Accessible.onPressAction: pick()
            Rectangle { visible: piece.on; y: 19; width: parent.width; height: 2; color: "#f3e9d2" }
            MouseArea { id: area; anchors.fill: parent; anchors.margins: -4; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: piece.pick() }
        }
    }
}
