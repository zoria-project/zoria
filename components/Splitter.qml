// Splitter.qml — draggable divider with a native feel: resize cursor, hairline that
// lights up on hover, drag reports the total offset since the press, double-click resets.
//   vertical: true  -> a vertical bar dragged left/right (between columns)
//   vertical: false -> a horizontal bar dragged up/down (between rows)
// Place it in the gap between two panes; its hit area is wider than the visible line.
import QtQuick
import qs.config

Item {
    id: root
    property bool vertical: true
    property int thickness: 9
    readonly property bool active: mouse.containsMouse || mouse.pressed

    signal started()
    signal dragged(real delta)     // offset from the press position, in scene pixels
    signal finished()
    signal reset()

    implicitWidth: vertical ? thickness : 0
    implicitHeight: vertical ? 0 : thickness

    // hairline
    Rectangle {
        anchors.centerIn: parent
        width: root.vertical ? (root.active ? 2 : 1) : parent.width
        height: root.vertical ? parent.height : (root.active ? 2 : 1)
        color: mouse.pressed ? Theme.fg : (mouse.containsMouse ? Theme.line : "transparent")
        Behavior on color { ColorAnimation { duration: 90 } }
    }
    // grip dots in the middle, like a sash
    Column {
        visible: root.vertical && root.active
        anchors.centerIn: parent
        spacing: 3
        Repeater { model: 3; Rectangle { width: 3; height: 3; color: Theme.fg } }
    }
    Row {
        visible: !root.vertical && root.active
        anchors.centerIn: parent
        spacing: 3
        Repeater { model: 3; Rectangle { width: 3; height: 3; color: Theme.fg } }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        cursorShape: root.vertical ? Qt.SplitHCursor : Qt.SplitVCursor
        property real origin: 0
        function scenePos(m) {
            const p = mapToItem(null, m.x, m.y)
            return root.vertical ? p.x : p.y
        }
        onPressed: m => { origin = scenePos(m); root.started() }
        onPositionChanged: m => { if (pressed) root.dragged(scenePos(m) - origin) }
        onReleased: root.finished()
        onCanceled: root.finished()
        onDoubleClicked: root.reset()
    }
}
