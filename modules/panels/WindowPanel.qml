// WindowPanel.qml — TASKS: fast keyboard-driven window switcher. Flat list (grouping by
// workspace was tried and dropped — see ROADMAP-2026-09-28.md: the protocol gives no way
// to know a window's workspace without visibly cycling through every workspace to check,
// which is not worth the flicker for a power-user list. Meta+Shift+` opens labwc's own
// native menu instead, grouped by workspace at zero cost, since labwc knows that mapping
// internally).
//
// Arrows move the selection. A digit jumps AND activates immediately, no Enter needed:
// with 9 or fewer windows one keypress always commits; past 9, it waits briefly (like the
// admin panel's own category jump) in case a second digit turns "1" into "12". Typing
// letters filters by name and still needs Enter (a fuzzy match is exploratory, unlike an
// exact row number) — but repeating the SAME letter cycles to the next match instead of
// re-landing on the first one, so several windows sharing a name (e.g. two Alacritty
// terminals) are each reachable by tapping the letter again rather than being stuck.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components
import "../../components/taskSearch.js" as TaskSearch

FloatingPanel {
    id: root
    key: "windows"
    modern: true
    defaultWidth: 600

    property int selectedIndex: 0
    property string typeBuffer: ""
    property string digitBuffer: ""

    // Most-recently-used first, not raw protocol discovery order, and the window you're
    // already in left out entirely — switching "to" the window you're currently in isn't
    // a real option, and leaving it in would waste row/digit 1 on a no-op. This way 1 is
    // always "my previous task", so tapping it twice bounces you back and forth like Alt-Tab.
    readonly property var sortedWindows: Windows.byRecency(Windows.windows).filter(w => w.id !== Windows.activeId)
    onSortedWindowsChanged: {
        selectedIndex = Math.max(0, Math.min(selectedIndex, sortedWindows.length - 1))
        Qt.callLater(ensureSelectionVisible)
    }

    function cancelInput() { digitTimer.stop(); typeTimer.stop(); typeBuffer = ""; digitBuffer = "" }
    function openPanel() { cancelInput(); selectedIndex = 0; scroll.contentY = 0; scope.forceActiveFocus() }
    onVisibleChanged: { if (visible) openPanel(); else cancelInput() }
    onSelectedIndexChanged: Qt.callLater(ensureSelectionVisible)
    function ensureSelectionVisible() {
        const row = windowRows.itemAt(selectedIndex)
        if (!row) return
        if (row.y < scroll.contentY) scroll.contentY = row.y
        else if (row.y + row.height > scroll.contentY + scroll.height)
            scroll.contentY = row.y + row.height - scroll.height
    }

    function moveSelection(d) {
        cancelInput()
        if (sortedWindows.length === 0) return
        selectedIndex = (selectedIndex + d + sortedWindows.length) % sortedWindows.length
    }
    function activateSelected() {
        cancelInput()
        const list = sortedWindows
        if (selectedIndex < 0 || selectedIndex >= list.length) return
        Windows.activate(list[selectedIndex].id)
        Panels.setOpen("windows", false)
    }
    Timer { id: digitTimer; interval: 450; onTriggered: root.commitDigit() }
    function pushDigit(d) {
        typeTimer.stop(); typeBuffer = ""
        digitBuffer += String(d)
        const n = Number(digitBuffer)
        if (digitBuffer.length >= 2 || n * 10 > sortedWindows.length) commitDigit()
        else digitTimer.restart()
    }
    function commitDigit() {
        digitTimer.stop()
        if (!root.visible) { digitBuffer = ""; return }
        const idx = Number(digitBuffer) - 1
        digitBuffer = ""
        if (idx >= 0 && idx < sortedWindows.length) { selectedIndex = idx; root.activateSelected() }
    }
    Timer { id: typeTimer; interval: 600; onTriggered: root.typeBuffer = "" }
    function windowName(w) { return (Compositor.nativeSession ? w.id.title : w.cls).toLowerCase() }
    function typeChar(ch) {
        digitTimer.stop(); digitBuffer = ""
        const match = TaskSearch.advance(typeBuffer, ch, sortedWindows.map(w => windowName(w)), selectedIndex)
        typeBuffer = match.buffer
        selectedIndex = match.index
        typeTimer.restart()
    }

    Flickable {
        id: scroll
        anchors.fill: parent; clip: true
        contentHeight: list.implicitHeight

        FocusScope {
            id: scope
            anchors.fill: parent
            focus: true
            Keys.onPressed: ev => {
                if (ev.key === Qt.Key_Escape) { Panels.setOpen("windows", false); ev.accepted = true }
                else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) { root.activateSelected(); ev.accepted = true }
                else if (ev.key === Qt.Key_Down || ev.key === Qt.Key_Tab) { root.moveSelection(1); ev.accepted = true }
                else if (ev.key === Qt.Key_Up || ev.key === Qt.Key_Backtab) { root.moveSelection(-1); ev.accepted = true }
                else if (ev.key >= Qt.Key_0 && ev.key <= Qt.Key_9) { root.pushDigit(ev.key - Qt.Key_0); ev.accepted = true }
                else if (ev.text && /[a-zA-Z]/.test(ev.text)) { root.typeChar(ev.text); ev.accepted = true }
            }

            Column {
                id: list
                width: parent.width
                spacing: 6
                Repeater {
                    id: windowRows
                    model: root.sortedWindows
                    Rectangle {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property bool isSelected: index === root.selectedIndex
                        width: list.width
                        height: 40
                        radius: Theme.radius
                        color: isSelected ? Theme.accent : (mouse.containsMouse ? Theme.bgRaised : "transparent")
                        Txt {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            text: (row.index + 1) + ". " + (Compositor.nativeSession ? row.modelData.id.title : row.modelData.cls) +
                                (Compositor.nativeSession && Windows.workspaceOf.has(row.modelData.id) ? "  ·  ws" + Windows.workspaceOf.get(row.modelData.id) : "")
                            color: row.isSelected ? Theme.onAccent : Theme.fg
                            font.pixelSize: Theme.fontLarge
                        }
                        MouseArea {
                            id: mouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: { root.selectedIndex = row.index; root.activateSelected() }
                        }
                    }
                }
            }
        }
    }
}
