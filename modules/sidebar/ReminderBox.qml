// ReminderBox.qml — the REMIND box in CONTROL (the list itself lives in the Reminders service): "18:30 call mum" or "25m stretch".
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

ColumnLayout {
    id: root
    spacing: 4
    property bool open: false

    function submit() {
        const when = whenField.text.trim()
        const what = textField.text.trim()
        if (when === "") { whenField.forceActiveFocus(); return }
        const command = commandField.text.trim()
        if (!Reminders.add(when, what, command)) {
            whenField.selectAll()
            whenField.forceActiveFocus()
            return
        }
        whenField.text = ""
        textField.text = ""
        commandField.text = ""
        textField.forceActiveFocus()
    }

    RowLayout {
        Layout.fillWidth: true
        visible: root.open
        spacing: 6
        Txt { text: Theme.say("THEN"); color: Theme.fgFaint; font.pixelSize: 9 }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 24
            color: Theme.bgAlt
            border.width: 1
            border.color: commandField.activeFocus ? Theme.line : Theme.lineDim
            TextInput {
                id: commandField
                anchors.fill: parent
                anchors.margins: 4
                verticalAlignment: Text.AlignVCenter
                color: Theme.fg
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
                selectByMouse: true
                onAccepted: root.submit()
                Txt {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: commandField.text === "" && !commandField.activeFocus
                    text: "optional command · user session only · no sudo"
                    color: Theme.fgFaint
                    font.pixelSize: Theme.fontSmall
                }
            }
        }
    }

    // --- input line (only while REMIND is armed)
    RowLayout {
        Layout.fillWidth: true
        visible: root.open
        spacing: 6

        Rectangle {
            Layout.preferredWidth: 74
            implicitHeight: 24
            color: Theme.bgAlt
            border.width: 1
            border.color: whenField.activeFocus ? Theme.line : Theme.lineDim
            TextInput {
                id: whenField
                anchors.fill: parent
                anchors.margins: 4
                verticalAlignment: Text.AlignVCenter
                color: Theme.fg
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
                selectByMouse: true
                selectionColor: Theme.fg
                selectedTextColor: Theme.bg
                onAccepted: root.submit()
                Txt {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: whenField.text === "" && !whenField.activeFocus
                    text: "18:30 / 25m"
                    color: Theme.fgFaint
                    font.pixelSize: Theme.fontSmall
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 24
            color: Theme.bgAlt
            border.width: 1
            border.color: textField.activeFocus ? Theme.line : Theme.lineDim
            TextInput {
                id: textField
                anchors.fill: parent
                anchors.margins: 4
                verticalAlignment: Text.AlignVCenter
                color: Theme.fg
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
                selectByMouse: true
                selectionColor: Theme.fg
                selectedTextColor: Theme.bg
                onAccepted: root.submit()
                Txt {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: textField.text === "" && !textField.activeFocus
                    text: "what to remind you of"
                    color: Theme.fgFaint
                    font.pixelSize: Theme.fontSmall
                }
            }
        }
        Btn { label: "SET"; fontSize: 10; onClicked: root.submit() }
    }

    // --- pending reminders
    Repeater {
        model: Reminders.upcoming
        RowLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: 6
            Txt {
                text: Theme.gBell
                color: Theme.amber
                font.pixelSize: Theme.fontSmall
            }
            Txt {
                Layout.fillWidth: true
                text: modelData.text + (modelData.command ? "  →  " + modelData.command : "")
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideRight
            }
            Txt {
                text: Reminders.when(modelData)
                color: Theme.fgDim
                font.pixelSize: Theme.fontSmall
            }
            Btn { label: "+10M"; fontSize: 9; flat: true; onClicked: Reminders.snooze(modelData, 600000) }
            Btn { label: Theme.gClose; fontSize: 11; flat: true; onClicked: Reminders.remove(modelData) }
        }
    }
}
