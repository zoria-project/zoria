// TimeField.qml — a small time entry for the download clip range (its own file: an inline component broke hot reload).
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.components

Rectangle {
    id: field
    signal accepted()
    property alias text: input.text
    required property string hint
    function focusInput() { input.forceActiveFocus(); input.selectAll() }
    Layout.fillWidth: true
    Layout.preferredWidth: 112
    Layout.minimumWidth: 72
    implicitHeight: 30
    color: Theme.bgAlt
    border.color: input.activeFocus ? Theme.line : Theme.lineDim
    TextInput {
        id: input
        anchors.fill: parent
        anchors.leftMargin: 7
        anchors.rightMargin: 7
        activeFocusOnTab: true
        verticalAlignment: TextInput.AlignVCenter
        color: Theme.fg
        selectionColor: Theme.fg
        selectedTextColor: Theme.bg
        font.family: Theme.font
        font.pixelSize: Theme.fontSmall
        clip: true
        Accessible.name: field.hint
        onAccepted: field.accepted()
        Txt { visible: input.text === ""; text: field.hint; color: Theme.fgFaint; height: parent.height; font.pixelSize: Theme.fontSmall }
    }
}
