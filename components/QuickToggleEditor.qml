// QuickToggleEditor.qml — titles, visibility and exact grid placement.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services

ColumnLayout {
    id: root
    spacing: 6
    property bool showHeading: true

    component Field: Rectangle {
        property alias text: field.text
        property string placeholder: ""
        signal accepted()
        implicitHeight: 28
        color: Theme.bg
        border.width: 1
        border.color: field.activeFocus ? Theme.line : Theme.lineDim
        radius: 5
        TextInput {
            id: field
            anchors.fill: parent
            anchors.margins: 6
            color: Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            selectByMouse: true
            clip: true
            onEditingFinished: parent.accepted()
            Txt { visible: field.text === "" && !field.activeFocus; text: parent.parent.placeholder; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
        }
    }

    Txt { visible: root.showHeading; text: Theme.say("QUICK TOGGLES"); font.bold: true; font.pixelSize: Theme.fontNormal }
    Txt {
        visible: root.showHeading
        Layout.fillWidth: true
        text: "Edit titles and place every button on an exact grid row and column. Span controls its width."
        color: Theme.fgDim
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
    }

    RowLayout {
        Layout.fillWidth: true
        Txt { Layout.fillWidth: true; text: Theme.say("GRID COLUMNS"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
        Btn { label: "−"; fontSize: 10; enabled: QuickToggles.columns > 1; onClicked: QuickToggles.setColumns(QuickToggles.columns - 1) }
        Txt { text: String(QuickToggles.columns); font.bold: true }
        Btn { label: "+"; fontSize: 10; enabled: QuickToggles.columns < 6; onClicked: QuickToggles.setColumns(QuickToggles.columns + 1) }
    }

    Repeater {
        model: QuickToggles.ids
        Rectangle {
            id: row
            required property string modelData
            readonly property var item: QuickToggles.get(modelData)
            Layout.fillWidth: true
            implicitHeight: 68
            radius: 7
            color: Theme.bgAlt
            border.width: 1
            border.color: Theme.lineDim

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 4
                RowLayout {
                    Layout.fillWidth: true
                    Field {
                        Layout.fillWidth: true
                        text: row.item ? row.item.title : ""
                        onAccepted: QuickToggles.setTitle(row.modelData, text)
                    }
                    Btn { label: row.item && row.item.shown !== false ? "ON" : "OFF"; active: !!row.item && row.item.shown !== false; fontSize: 9; onClicked: QuickToggles.toggle(row.modelData) }
                    Btn { visible: !!row.item && !row.item.builtin; label: "DELETE"; danger: true; confirm: true; fontSize: 9; onClicked: QuickToggles.remove(row.modelData) }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Txt { text: Theme.say("ROW ") + ((row.item ? row.item.row : 0) + 1); color: Theme.fgDim; font.pixelSize: 10 }
                    Btn { label: "−"; fontSize: 9; enabled: !!row.item && row.item.row > 0; onClicked: QuickToggles.shift(row.modelData, "row", -1) }
                    Btn { label: "+"; fontSize: 9; onClicked: QuickToggles.shift(row.modelData, "row", 1) }
                    Txt { text: Theme.say("COL ") + ((row.item ? row.item.column : 0) + 1); color: Theme.fgDim; font.pixelSize: 10 }
                    Btn { label: "−"; fontSize: 9; enabled: !!row.item && row.item.column > 0; onClicked: QuickToggles.shift(row.modelData, "column", -1) }
                    Btn { label: "+"; fontSize: 9; enabled: !!row.item && row.item.column < QuickToggles.columns - 1; onClicked: QuickToggles.shift(row.modelData, "column", 1) }
                    Txt { text: Theme.say("SPAN ") + (row.item ? row.item.span : 1); color: Theme.fgDim; font.pixelSize: 10 }
                    Btn { label: "−"; fontSize: 9; enabled: !!row.item && row.item.span > 1; onClicked: QuickToggles.shift(row.modelData, "span", -1) }
                    Btn { label: "+"; fontSize: 9; enabled: !!row.item && row.item.column + row.item.span < QuickToggles.columns; onClicked: QuickToggles.shift(row.modelData, "span", 1) }
                    Item { Layout.fillWidth: true }
                }
            }
        }
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.lineDim }
    Txt { text: Theme.say("ADD QUICK TOGGLE"); font.bold: true; font.pixelSize: Theme.fontSmall }
    Field { id: titleField; Layout.fillWidth: true; placeholder: "Title" }
    RowLayout {
        Layout.fillWidth: true
        Field { id: commandField; Layout.fillWidth: true; placeholder: "Command · no sudo" }
        Btn {
            label: "ADD"
            fontSize: 9
            onClicked: if (QuickToggles.add(titleField.text, commandField.text)) { titleField.text = ""; commandField.text = "" }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Item { Layout.fillWidth: true }
        Btn { label: "RESET QUICK GRID"; fontSize: 9; confirm: true; onClicked: QuickToggles.reset() }
    }
}
