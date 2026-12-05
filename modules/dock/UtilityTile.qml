// UtilityTile.qml — one raised slab of the NEXTSTEP dock (PRESETS 12.8): the clock, the load meter, the battery, the Recycler.
// Same size as an application tile; a click can open something; the content is whatever the caller puts inside.
import QtQuick
import qs.config
import qs.components

Item {
    id: root
    property int size: Config.dockIconSize
    default property alias content: face.data
    property bool pressed: mouse.pressed
    signal clicked()
    width: size + 4; height: size + 4
    Box {
        id: face
        anchors.fill: parent
        shadowEnabled: false
        color: root.pressed ? Qt.darker(Theme.bgRaised, 1.15) : Theme.bgRaised      // a pressed tile sinks
        Behavior on color { enabled: false; ColorAnimation { duration: 0 } }
    }
    transform: Translate { y: root.pressed ? 1 : 0 }                                // one pixel, instantly
    MouseArea { id: mouse; anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.clicked() }
}
