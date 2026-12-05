// ActionPicker.qml — what a shortcut should do (TUNER → SHORTCUTS).
import QtQuick
import qs.config
import qs.services
import qs.components

Rectangle {
    id: root
    signal picked(string action)

    implicitHeight: col.implicitHeight + 10
    color: Theme.bgAlt
    border.width: 1
    border.color: Theme.lineDim

    Column {
        id: col
        anchors.fill: parent
        anchors.margins: 5
        spacing: 4

        Flow {
            width: parent.width
            spacing: 4
            Repeater {
                model: Shortcuts.actions.filter(a => a.id !== "cmd:")
                Btn {
                    required property var modelData
                    label: modelData.label
                    fontSize: 10
                    onClicked: root.picked(modelData.id)
                }
            }
        }

        Row {
            width: parent.width
            spacing: 4
            Rectangle {
                width: Math.max(80, parent.width - 90)
                height: 22
                color: Theme.bg
                border.width: 1
                border.color: cmd.activeFocus ? Theme.line : Theme.lineDim
                TextInput {
                    id: cmd
                    anchors.fill: parent
                    anchors.leftMargin: 5
                    anchors.rightMargin: 5
                    verticalAlignment: Text.AlignVCenter
                    color: Theme.fg
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSmall
                    selectByMouse: true
                    selectionColor: Theme.fg
                    selectedTextColor: Theme.bg
                    onAccepted: if (text.trim() !== "") root.picked("cmd:" + text.trim())
                }
                Txt {
                    anchors.left: parent.left
                    anchors.leftMargin: 5
                    anchors.verticalCenter: parent.verticalCenter
                    visible: cmd.text === "" && !cmd.activeFocus
                    text: "…or a shell command"
                    color: Theme.fgFaint
                    font.pixelSize: Theme.fontSmall
                }
            }
            Btn {
                label: "COMMAND"
                fontSize: 10
                enabled: cmd.text.trim() !== ""
                onClicked: root.picked("cmd:" + cmd.text.trim())
            }
        }
    }
}
