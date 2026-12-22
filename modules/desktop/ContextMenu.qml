// ContextMenu.qml — one plain menu at the pointer (services/Menus.qml): the desktop's root menu and a task button's
// window menu. A full-screen overlay holds it, so a click anywhere else, or Esc, closes it. Click to open, click to choose.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Menus.screen || Ui.targetScreen || Quickshell.screens[0]
    visible: Menus.shown
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    WlrLayershell.namespace: "zoria-menu"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: visible ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    readonly property int rowH: Math.max(22, Theme.fontNormal + 12)
    property int current: -1
    onVisibleChanged: if (visible) { current = -1; scroll.contentY = 0; keys.forceActiveFocus() }
    function step(d) {
        const n = Menus.items.length
        if (n === 0) return
        let i = current
        if (i < 0 && d < 0) i = 0
        for (let k = 0; k < n; ++k) {
            i = (i + d + n) % n
            if (!Menus.items[i]) continue
            current = i
            const row = entries.itemAt(i)
            if (row && row.y < scroll.contentY) scroll.contentY = row.y
            else if (row && row.y + row.height > scroll.contentY + scroll.height)
                scroll.contentY = row.y + row.height - scroll.height
            return
        }
    }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onPressed: Menus.close() }
    FocusScope {
        id: keys
        anchors.fill: parent
        focus: true
        Keys.onPressed: ev => {
            if (ev.key === Qt.Key_Escape) Menus.close()
            else if (ev.key === Qt.Key_Down) root.step(1)
            else if (ev.key === Qt.Key_Up) root.step(-1)
            else if ((ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) && root.current >= 0) Menus.activate(Menus.items[root.current])
            else return
            ev.accepted = true
        }
    }
    Rectangle {
        id: box
        x: Math.max(2, Math.min(root.width - width - 2, Menus.x))
        y: Math.max(2, Math.min(root.height - height - 2, Menus.y))
        width: Math.max(140, col.implicitWidth + 2 * border.width)
        height: Math.min(root.height - 4, col.implicitHeight + 2 * border.width)
        color: Theme.bgRaised
        radius: Math.min(Theme.radius, 6)
        border.width: Math.max(1, Theme.border)
        border.color: Theme.line
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }       // a click on the frame does not close
        Flickable {
            id: scroll
            anchors.fill: parent
            anchors.margins: box.border.width
            contentHeight: col.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: col
                width: Math.max(140 - 2 * box.border.width, implicitWidth)
                Repeater {
                    id: entries
                    model: Menus.items
                    Item {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property bool separator: modelData === null
                        readonly property bool hot: !separator && (mouse.containsMouse || root.current === index)
                        readonly property string hint: separator ? "" : row.modelData.hint || ""        // whose it is, at the right
                        implicitWidth: label.implicitWidth + 28 + (hint !== "" ? whose.implicitWidth + 24 : 0)
                        width: Math.max(implicitWidth, col.width)
                        height: separator ? 7 : root.rowH
                        Rectangle { visible: row.separator; anchors.verticalCenter: parent.verticalCenter; x: 4; width: parent.width - 8; height: 1; color: Theme.lineDim }
                        Rectangle { visible: row.hot; anchors.fill: parent; color: Theme.accent }
                        Text {
                            id: label
                            visible: !row.separator
                            anchors.verticalCenter: parent.verticalCenter
                            x: 14
                            textFormat: Text.PlainText
                            text: row.separator ? "" : row.modelData.label
                            color: row.hot ? Theme.onAccent : Theme.fg
                            font.family: Theme.font
                            font.pixelSize: Theme.fontNormal
                        }
                        Text {
                            id: whose
                            visible: row.hint !== ""
                            anchors.right: parent.right
                            anchors.rightMargin: 14
                            anchors.baseline: label.baseline
                            textFormat: Text.PlainText
                            text: row.hint
                            color: row.hot ? Theme.onAccent : Theme.fgDim
                            font.family: Theme.font
                            font.pixelSize: Math.max(10, Theme.fontSmall - 2)
                        }
                        MouseArea {
                            id: mouse
                            anchors.fill: parent
                            enabled: !row.separator
                            hoverEnabled: true
                            acceptedButtons: Qt.AllButtons
                            onContainsMouseChanged: if (containsMouse) root.current = row.index
                            onClicked: Menus.activate(row.modelData)
                        }
                    }
                }
            }
        }
    }
}
