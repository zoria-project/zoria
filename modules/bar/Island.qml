// Island.qml — one group of the bar on a soft rounded island of its own (Config.barIslands, STANDARD): the eye reads the
// bar as a few chunks (where I am, what is running, how the machine is) instead of one long line of equal things.
// Without islands it is only a row with the bar's own spacing, so the bar lays its children out exactly as before.
import QtQuick
import QtQuick.Layouts
import qs.config

Item {
    id: root
    default property alias content: row.data
    property bool shown: true
    property bool tinted: true                     // its own soft tint (not when the bar draws each group as a floating piece)                      // whether anything inside is visible (the caller knows; a layout cannot)
    readonly property bool on: Config.barIslands
    readonly property int pad: on ? 5 : 0
    visible: shown
    implicitWidth: row.implicitWidth + 2 * pad
    implicitHeight: row.implicitHeight
    Layout.fillHeight: true
    Layout.leftMargin: on ? 3 : 0
    Layout.rightMargin: on ? 3 : 0

    Rectangle {
        visible: root.on && root.tinted
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: Math.min(parent.height - 8, 38)
        // soft and round on a tonal look (STANDARD); on a hard-edged one (GHOST, square corners) a plain box in its line
        // colour, as the soft tint alone did not show on its near-black bar
        radius: Theme.tonal || Theme.radius >= 6 ? height / 2 : Theme.radius
        color: Theme.alpha(Theme.fg, Theme.tonal ? 0.055 : 0.09)
        border.width: 1
        border.color: Theme.tonal ? Theme.alpha(Theme.fg, 0.04) : Theme.line
    }
    RowLayout {
        id: row
        x: root.pad
        width: implicitWidth
        height: parent.height
        spacing: 2
    }
}
