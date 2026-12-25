// ControlBlockEditor.qml — shared editor used by COMMANDS and TUNER.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services

ColumnLayout {
    id: root
    spacing: 6

    component BlockField: Rectangle {
        property alias text: input.text
        property string placeholder: ""
        signal accepted()
        function type() { input.forceActiveFocus() }
        implicitHeight: 28
        color: Theme.bgAlt
        border.width: 1
        border.color: input.activeFocus ? Theme.line : Theme.lineDim
        radius: 6
        TextInput {
            id: input
            anchors.fill: parent
            anchors.margins: 6
            verticalAlignment: Text.AlignVCenter
            color: Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            selectByMouse: true
            clip: true
            onAccepted: parent.accepted()
            Txt {
                anchors.verticalCenter: parent.verticalCenter
                visible: input.text === "" && !input.activeFocus
                text: parent.parent.placeholder
                color: Theme.fgFaint
                font.pixelSize: Theme.fontSmall
            }
        }
    }

    function submit() {
        if (!ControlBlocks.add(titleField.text, bodyField.text, commandField.text)) {
            titleField.type()
            return
        }
        titleField.text = ""; bodyField.text = ""; commandField.text = ""
    }

    ControlLayoutEditor { Layout.fillWidth: true }
    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.lineDim }

    Txt { text: Theme.say("CUSTOM CONTROL BLOCKS"); font.bold: true; font.pixelSize: Theme.fontNormal }
    Txt {
        Layout.fillWidth: true
        text: "Cards stay in CONTROL. Commands run in the user session; sudo, su, doas and pkexec are rejected."
        color: Theme.fgDim
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
    }
    BlockField { id: titleField; Layout.fillWidth: true; placeholder: "block title"; onAccepted: root.submit() }
    BlockField { id: bodyField; Layout.fillWidth: true; placeholder: "text / value / note"; onAccepted: root.submit() }
    RowLayout {
        Layout.fillWidth: true
        BlockField { id: commandField; Layout.fillWidth: true; placeholder: "optional command · no sudo"; onAccepted: root.submit() }
        Btn { label: "ADD"; fontSize: 10; onClicked: root.submit() }
    }
    Item { Layout.fillWidth: true; implicitHeight: 4 }
    Repeater {
        model: ControlBlocks.items
        Box {
            required property var modelData
            required property int index
            Layout.fillWidth: true
            implicitHeight: line.implicitHeight + 14
            color: Theme.bgAlt
            border.color: Theme.lineDim
            radius: 7
            RowLayout {
                id: line
                anchors.fill: parent
                anchors.margins: 7
                spacing: 5
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Txt { text: modelData.title; font.bold: true; font.pixelSize: Theme.fontSmall }
                    Txt { Layout.fillWidth: true; text: modelData.body || modelData.command || "empty"; color: Theme.fgDim; font.pixelSize: 10; elide: Text.ElideRight }
                }
                Btn { label: "↑"; fontSize: 10; enabled: index > 0; onClicked: ControlBlocks.move(modelData, -1) }
                Btn { label: "↓"; fontSize: 10; enabled: index < ControlBlocks.items.length - 1; onClicked: ControlBlocks.move(modelData, 1) }
                Btn { visible: !!modelData.command; label: "RUN"; fontSize: 9; onClicked: ControlBlocks.run(modelData) }
                Btn { label: "DELETE"; fontSize: 9; danger: true; confirm: true; onClicked: ControlBlocks.remove(modelData) }
            }
        }
    }
    Txt { visible: ControlBlocks.items.length === 0; text: "-- no custom blocks --"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
}
