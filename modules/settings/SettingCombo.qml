// SettingCombo.qml — the closed drop-down of the settings window: the current choice and an arrow. The choices open below
// the row that owns it (SettingRow, PartsPage, the colour packs); this only shows what is chosen and asks to open.
// Click, Space or Enter opens and closes it; Esc closes it.
import QtQuick
import qs.config
import qs.components

Rectangle {
    id: root
    property string text: ""
    property color textColor: Theme.fg
    property bool open: false
    signal toggled()

    implicitWidth: 220
    implicitHeight: 28
    radius: Math.min(Theme.radius, 4)
    color: mouse.containsMouse || open ? Theme.bgRaised : Theme.bg
    border.width: activeFocus ? 2 : 1
    border.color: activeFocus || open ? Theme.accent : Theme.lineDim
    opacity: enabled ? 1 : 0.45
    activeFocusOnTab: visible
    Accessible.role: Accessible.ComboBox
    Accessible.name: text
    Accessible.onPressAction: toggled()
    Keys.onPressed: ev => {
        if (ev.key === Qt.Key_Space || ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) { root.toggled(); ev.accepted = true }
        else if (ev.key === Qt.Key_Escape && root.open) { root.toggled(); ev.accepted = true }
    }

    Txt {
        anchors.left: parent.left
        anchors.right: arrow.left
        anchors.leftMargin: 9
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        text: root.text
        color: root.textColor
        font.pixelSize: Theme.fontSmall
        elide: Text.ElideRight
    }
    Txt {
        id: arrow
        anchors.right: parent.right
        anchors.rightMargin: 9
        anchors.verticalCenter: parent.verticalCenter
        text: root.open ? "▴" : "▾"
        color: Theme.fgDim
        font.pixelSize: Theme.fontSmall
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.toggled()
    }
}
