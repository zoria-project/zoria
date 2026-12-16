// The keyboard belongs to this layer only after the compositor gives it focus.
// Keep the selection tied to an entry, even when a volume disappears above it.
import QtQuick

ListView {
    id: list
    property string selection: ""
    readonly property int selected: selection ? model.findIndex(e => keyOf(e) === selection) : -1
    signal openEntry(var entry)
    signal previewEntry(var entry)
    signal menuEntry(var entry, real x, real y)
    clip: true
    focus: true
    keyNavigationEnabled: false
    boundsBehavior: Flickable.StopAtBounds
    currentIndex: selected
    highlightMoveDuration: 0
    function keyOf(e) { return e.appId ? "app:" + e.appId : (e.shortcut ? "file:" : "place:") + e.path }
    function select(index) {
        selection = model[index] ? keyOf(model[index]) : ""
        if (selected >= 0) positionViewAtIndex(selected, ListView.Contain)
    }
    Keys.onPressed: ev => {
        if (!count) return
        const e = model[selected]
        if (ev.key === Qt.Key_Escape) select(-1)
        else if (ev.key === Qt.Key_Home) select(0)
        else if (ev.key === Qt.Key_End) select(count - 1)
        else if (ev.key === Qt.Key_Down || ev.key === Qt.Key_Right) select(Math.min(count - 1, selected + 1))
        else if (ev.key === Qt.Key_Up || ev.key === Qt.Key_Left) select(selected < 0 ? count - 1 : Math.max(0, selected - 1))
        else if (!e) return
        else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) {
            if (!ev.isAutoRepeat) openEntry(e)
        } else if (ev.key === Qt.Key_Space) {
            if (!ev.isAutoRepeat && e.path && e.path.startsWith("/")) previewEntry(e)
        } else if (ev.key === Qt.Key_Menu || (ev.key === Qt.Key_F10 && ev.modifiers & Qt.ShiftModifier)) {
            if (currentItem) menuEntry(e, width / 2, currentItem.y - contentY + currentItem.height / 2)
        } else return
        ev.accepted = true
    }
}
