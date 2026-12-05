// SettingSwitch.qml — an on/off switch for the settings window: a track with a knob. Click, Space or Enter flips it.
// Round in rounded presets, square in square ones; the colours are the theme's.
import QtQuick
import qs.config
import qs.services

Rectangle {
    id: root
    property bool checked: false
    signal toggled()
    function flip() { Sounds.toggle(!checked); toggled() }      // the click of the switch (services/Sounds.qml)

    implicitWidth: 38
    implicitHeight: 20
    radius: Theme.radius > 0 ? height / 2 : 0
    color: checked ? Theme.accent : Theme.bgRaised
    border.width: activeFocus ? 2 : 1
    border.color: activeFocus ? Theme.fg : checked ? Theme.accent : mouse.containsMouse ? Theme.line : Theme.lineDim
    opacity: enabled ? 1 : 0.45
    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.checkable: true
    Accessible.checked: checked
    Accessible.onToggleAction: flip()
    Keys.onPressed: ev => {
        if (ev.key === Qt.Key_Space || ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) { root.flip(); ev.accepted = true }
    }
    Behavior on color { ColorAnimation { duration: Theme.anim } }

    Rectangle {
        width: parent.height - 8
        height: width
        radius: Theme.radius > 0 ? width / 2 : 0
        anchors.verticalCenter: parent.verticalCenter
        x: root.checked ? parent.width - width - 4 : 4
        color: root.checked ? Theme.onAccent : Theme.fgDim
        Behavior on x { NumberAnimation { duration: Theme.anim; easing.type: Easing.OutCubic } }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.flip()
    }
}
