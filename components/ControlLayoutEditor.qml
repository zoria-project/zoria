// ControlLayoutEditor.qml — order/show/hide built-in CONTROL sections.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services

ColumnLayout {
    spacing: 6
    Txt { text: "BUILT-IN CONTROL SECTIONS"; font.bold: true; font.pixelSize: Theme.fontNormal }
    Txt {
        Layout.fillWidth: true
        text: "Move the sections already present in CONTROL. HIDE removes one from the view; SHOW adds it back."
        color: Theme.fgDim
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
    }
    Repeater {
        model: ControlLayout.items
        Rectangle {
            id: sectionRow
            required property var modelData
            required property int index
            readonly property bool quickSection: modelData.key === "quick"
            property bool expanded: false
            Layout.fillWidth: true
            implicitHeight: headerRow.implicitHeight + (quickSection && expanded ? quickEditor.implicitHeight + 8 : 0) + 12
            radius: 7
            color: Theme.bgAlt
            border.width: 1
            border.color: Theme.lineDim

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 6

                RowLayout {
                    id: headerRow
                    Layout.fillWidth: true
                    spacing: 5
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 26
                        color: Theme.bg
                        border.width: 1
                        border.color: titleInput.activeFocus ? Theme.line : "transparent"
                        radius: 4
                        TextInput {
                            id: titleInput
                            anchors.fill: parent
                            anchors.margins: 5
                            text: sectionRow.modelData.label
                            color: sectionRow.modelData.shown ? Theme.fg : Theme.fgFaint
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSmall
                            font.bold: true
                            selectByMouse: true
                            onEditingFinished: ControlLayout.setLabel(sectionRow.modelData, text)
                        }
                    }
                    Rectangle {
                        Layout.preferredWidth: 42
                        implicitHeight: 26
                        color: Theme.bg
                        border.width: 1
                        border.color: rowInput.activeFocus ? Theme.line : Theme.lineDim
                        radius: 4
                        TextInput {
                            id: rowInput
                            anchors.fill: parent
                            anchors.margins: 5
                            text: String(sectionRow.index + 1)
                            color: Theme.fgDim
                            font.family: Theme.font
                            font.pixelSize: 10
                            horizontalAlignment: Text.AlignHCenter
                            validator: IntValidator { bottom: 1; top: ControlLayout.items.length }
                            onAccepted: { ControlLayout.setRow(sectionRow.modelData, Number(text) - 1); focus = false }
                            onEditingFinished: ControlLayout.setRow(sectionRow.modelData, Number(text) - 1)
                        }
                    }
                    Btn {
                        visible: sectionRow.quickSection
                        label: sectionRow.expanded ? "▴" : "▾"
                        fontSize: 10
                        active: sectionRow.expanded
                        onClicked: sectionRow.expanded = !sectionRow.expanded
                    }
                    Btn { label: "↑"; fontSize: 10; enabled: sectionRow.index > 0; onClicked: ControlLayout.move(sectionRow.modelData, -1) }
                    Btn { label: "↓"; fontSize: 10; enabled: sectionRow.index < ControlLayout.items.length - 1; onClicked: ControlLayout.move(sectionRow.modelData, 1) }
                    Btn {
                        label: sectionRow.modelData.shown ? "HIDE" : "SHOW"
                        fontSize: 9
                        active: sectionRow.modelData.shown
                        onClicked: ControlLayout.toggle(sectionRow.modelData)
                    }
                }

                QuickToggleEditor {
                    id: quickEditor
                    Layout.fillWidth: true
                    visible: sectionRow.quickSection && sectionRow.expanded
                    showHeading: false
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Item { Layout.fillWidth: true }
        Btn { label: "RESET ORDER"; fontSize: 9; confirm: true; onClicked: ControlLayout.reset() }
    }
}
