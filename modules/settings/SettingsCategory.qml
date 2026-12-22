// SettingsCategory.qml — a heading in the settings' sidebar (SettingsPanel.qml): a click, Enter or Space unfolds its pages
// and folds the others. Folded it says how many pages it holds, and a dot marks one with changes.
import QtQuick
import qs.config
import qs.components

Rectangle {
    id: heading
    property string title: ""
    property bool open: false
    property int pages: 0
    property bool changed: false
    signal toggled()
    height: 34
    radius: Math.min(Theme.radius, 6)
    color: mouse.containsMouse || activeFocus ? Theme.bgRaised : "transparent"
    border.width: activeFocus ? 1 : 0
    border.color: Theme.accent
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: title
    Accessible.description: open ? "Unfolded" : pages + " pages"
    Accessible.onPressAction: toggled()
    Keys.onPressed: ev => {
        if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { toggled(); ev.accepted = true }
        else if (ev.key === Qt.Key_Down || ev.key === Qt.Key_Up) {
            const next = nextItemInFocusChain(ev.key === Qt.Key_Down)
            if (next) next.forceActiveFocus(ev.key === Qt.Key_Down ? Qt.TabFocusReason : Qt.BacktabFocusReason)
            ev.accepted = true
        }
    }
    Txt { x: 8; width: 18; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter; text: heading.open ? "▾" : "▸"; color: Theme.fgDim; font.pixelSize: Theme.fontNormal }
    Txt { x: 35; anchors.verticalCenter: parent.verticalCenter; text: heading.title; font.pixelSize: Theme.fontNormal; font.bold: true }
    Txt {
        anchors.right: parent.right
        anchors.rightMargin: 9
        anchors.verticalCenter: parent.verticalCenter
        visible: !heading.open && !heading.changed
        text: heading.pages
        color: Theme.fgFaint
        font.pixelSize: Theme.fontSmall
    }
    Rectangle { visible: !heading.open && heading.changed; anchors.right: parent.right; anchors.rightMargin: 9; anchors.verticalCenter: parent.verticalCenter; width: 6; height: 6; radius: Theme.radius > 0 ? 3 : 0; color: Theme.accent }
    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: heading.toggled() }
}
