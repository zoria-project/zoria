// FolderLabel.qml — the folder the launcher searches in, as a label at the start of its field (the user, 2026-12-22: "wariant z
// folderem jako etykietą"). Tab on a folder puts it there; Backspace in the empty field, or a click on it, takes it away.
import QtQuick
import qs.config
import qs.components

Item {
    id: root
    required property var launcher
    property alias fontSize: name.font.pixelSize
    property real most: 200                       // how wide it may get; a longer path gives way in its middle
    visible: launcher.folder !== ""
    width: visible ? Math.min(most, Math.ceil(room.advanceWidth) + 17) : 0

    TextMetrics { id: room; font: name.font; text: root.launcher.folder }
    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: Math.min(parent.height - 4, name.implicitHeight + 4)
        radius: Theme.tonal ? Theme.soft(height / 2) : Math.min(Theme.radius, 4)
        color: Theme.accent
        Txt {
            id: name
            anchors.fill: parent
            anchors.leftMargin: 8; anchors.rightMargin: 8
            text: root.launcher.folder
            color: Theme.onAccent
            elide: Text.ElideMiddle
        }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.launcher.leaveFolder() }
    }
}
