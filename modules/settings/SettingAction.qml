// SettingAction.qml — a row of the settings window that does something instead of holding a value: what it does on the
// left, its buttons on the right. The same measures as SettingRow, so both mix in one SettingCard.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.components

Item {
    id: root
    property string title: ""
    property string note: ""
    property color noteColor: Theme.fgDim
    property bool separator: false              // a line above, when it follows another row
    default property alias controls: tools.data

    width: parent ? parent.width : 0
    implicitHeight: Math.max(44, texts.implicitHeight + 18)

    Rectangle { visible: root.separator; x: 14; width: parent.width - 28; height: 1; color: Theme.lineDim }
    RowLayout {
        x: 14
        width: parent.width - 26
        height: parent.height
        spacing: 12
        Column {
            id: texts
            Layout.fillWidth: true
            Layout.preferredWidth: 100
            Layout.alignment: Qt.AlignVCenter
            spacing: 2
            Txt { width: parent.width; text: root.title; font.pixelSize: Theme.fontNormal; elide: Text.ElideRight }
            Txt {
                width: parent.width
                visible: text !== ""
                text: root.note
                color: root.noteColor
                font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                wrapMode: Text.Wrap
            }
        }
        RowLayout { id: tools; spacing: 6 }
    }
}
