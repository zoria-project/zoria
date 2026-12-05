// Island.qml — one group of the bar on a soft rounded island of its own (Config.barIslands, STANDARD): the eye reads the
// bar as a few chunks (where I am, what is running, how the machine is) instead of one long line of equal things.
// Without islands it is only a row with the bar's own spacing, so the bar lays its children out exactly as before.
import QtQuick
import QtQuick.Layouts
import qs.config

Item {
    id: root
    default property alias content: row.data
    property bool shown: true                      // whether anything inside is visible (the caller knows; a layout cannot)
    readonly property bool on: Config.barIslands
    readonly property int pad: on ? 5 : 0
    visible: shown
    implicitWidth: row.implicitWidth + 2 * pad
    implicitHeight: row.implicitHeight
    Layout.fillHeight: true
    Layout.leftMargin: on ? 3 : 0
    Layout.rightMargin: on ? 3 : 0

    Rectangle {
        visible: root.on
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: Math.min(parent.height - 8, 38)
        radius: height / 2
        color: Theme.alpha(Theme.fg, 0.055)
        border.width: 1
        border.color: Theme.alpha(Theme.fg, 0.04)
    }
    RowLayout {
        id: row
        x: root.pad
        width: implicitWidth
        height: parent.height
        spacing: 2
    }
}
