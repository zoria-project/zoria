// WindowList.qml — TASKS: the keyboard-driven window list (ROADMAP 63); WindowPanel.qml is the small window it sits in. Every window of every workspace, the one you
// came from first (most recently used), the one you are in left out. A row says which window it is: its title, its
// application, the workspace it is on (Hyprland's and Wayfire's IPC know; elsewhere what the shell has seen) and
// whether it is minimised; two windows with the same title are told apart by a number.
//
// Arrows move the selection. A digit jumps AND activates immediately, no Enter needed: with 9 or fewer windows one
// keypress always commits; past 9 it waits briefly in case a second digit turns "1" into "12". Typing letters finds a
// window by its title or its application and still needs Enter; repeating the SAME letter goes to the next match.
// The selection stays on its window while others open and close.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components
import "../../components/taskSearch.js" as TaskSearch

Item {
    id: root
    property bool shown: false                 // set by the window around it
    onShownChanged: { if (shown) openPanel(); else cancelInput() }
    Component.onCompleted: if (shown) Qt.callLater(openPanel)      // built on the first open: that change has passed already
    implicitHeight: list.implicitHeight
    readonly property int rowHeight: 32

    property int selectedIndex: 0
    property string typeBuffer: ""
    property string digitBuffer: ""

    // Most-recently-used first, not raw protocol discovery order, and the window you're
    // already in left out entirely — switching "to" the window you're currently in isn't
    // a real option, and leaving it in would waste row/digit 1 on a no-op. This way 1 is
    // always "my previous task", so tapping it twice bounces you back and forth like Alt-Tab.
    // The window you are in is remembered as the list opens: on Hyprland and Wayfire the list itself takes the focus,
    // so a moment later no window is the active one any more.
    readonly property var sortedWindows: Windows.byRecency(Windows.windows).filter(w => w.id !== Windows.tasksFrom)
    // the selection is a window, not a row: when the list changes under it, it stays on that window
    property var selectedWin: null
    function keep() { selectedWin = selectedIndex >= 0 && selectedIndex < sortedWindows.length ? sortedWindows[selectedIndex].id : null }
    onSortedWindowsChanged: {
        const at = selectedWin === null ? -1 : sortedWindows.findIndex(w => w.id === selectedWin)
        selectedIndex = at >= 0 ? at : Math.max(0, Math.min(selectedIndex, sortedWindows.length - 1))
        if (at < 0) keep()
        Qt.callLater(ensureSelectionVisible)
    }
    Binding { target: Windows; property: "wantPlaces"; value: root.shown }

    function titleOf(w) { return String(Compositor.nativeSession ? ((w.id && w.id.title) || "") : (Windows.titles[w.id] || "")) }
    function appOf(w) { const c = String(w.cls || ""); return c.indexOf(".") >= 0 ? c.split(".").pop() : c }
    // what a row is called: the title, or the application when there is none; the same name twice gets a number
    readonly property var names: {
        const seen = {}, out = []
        for (const w of sortedWindows) {
            const base = titleOf(w) || appOf(w)
            const k = w.cls + "\n" + base
            seen[k] = (seen[k] || 0) + 1
            out.push(seen[k] > 1 ? base + "  (" + seen[k] + ")" : base)
        }
        return out
    }

    function cancelInput() { digitTimer.stop(); typeTimer.stop(); typeBuffer = ""; digitBuffer = "" }
    function openPanel() { cancelInput(); Windows.tasksFrom = Windows.whereYouAre(); selectedIndex = 0; keep(); scroll.contentY = 0; scope.forceActiveFocus() }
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
        keep()
    }
    function activateSelected() {
        cancelInput()
        const list = sortedWindows
        if (selectedIndex < 0 || selectedIndex >= list.length) return
        // The list lets go of the keyboard first: Hyprland gives a window no focus while a layer holds the keyboard
        // exclusively, so the window is asked for a moment after the list has closed.
        go.target = list[selectedIndex].id
        Panels.setOpen("windows", false)
        go.restart()
    }
    Timer { id: go; property var target: null; interval: 90; onTriggered: { if (target) Windows.activate(target); target = null } }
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
        if (!root.shown) { digitBuffer = ""; return }
        const idx = Number(digitBuffer) - 1
        digitBuffer = ""
        if (idx >= 0 && idx < sortedWindows.length) { selectedIndex = idx; keep(); root.activateSelected() }
    }
    Timer { id: typeTimer; interval: 600; onTriggered: root.typeBuffer = "" }
    function windowName(w) { return (titleOf(w) + " " + w.cls).toLowerCase() }
    function typeChar(ch) {
        digitTimer.stop(); digitBuffer = ""
        const match = TaskSearch.advance(typeBuffer, ch, sortedWindows.map(w => windowName(w)), selectedIndex)
        typeBuffer = match.buffer
        selectedIndex = match.index
        keep()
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
                else if (ev.text && /[a-zA-Z]/.test(ev.text) && !(ev.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) { root.typeChar(ev.text); ev.accepted = true }
            }

            Column {
                id: list
                width: parent.width
                spacing: 2
                Repeater {
                    id: windowRows
                    model: root.sortedWindows
                    Rectangle {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property bool isSelected: index === root.selectedIndex
                        width: list.width
                        height: root.rowHeight
                        radius: Theme.radius
                        color: isSelected ? Theme.accent : (mouse.containsMouse ? Theme.bgRaised : "transparent")
                        readonly property color ink: isSelected ? Theme.onAccent : Theme.fg
                        readonly property color dim: isSelected ? Theme.onAccent : Theme.fgDim
                        readonly property string place: Windows.workspaceLabel(modelData.id)
                        readonly property bool away: Windows.isMinimized(modelData.id)
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 10
                            Txt {
                                Layout.preferredWidth: 22
                                horizontalAlignment: Text.AlignRight
                                text: row.index + 1
                                color: row.dim
                                font.pixelSize: Theme.fontNormal
                            }
                            AppIcon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: Icons.resolve("", row.modelData.cls)
                                fallbackText: root.appOf(row.modelData)
                                ink: row.ink
                            }
                            Txt {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: root.names[row.index] || ""
                                color: row.ink
                                opacity: row.away ? 0.7 : 1
                                font.pixelSize: Theme.fontNormal
                            }
                            Txt {
                                visible: text !== "" && text.toLowerCase() !== String(root.names[row.index] || "").toLowerCase()
                                text: root.appOf(row.modelData)
                                color: row.dim
                                font.pixelSize: Theme.fontSmall
                            }
                            Txt {
                                visible: row.away
                                text: "minimised"
                                color: row.dim
                                font.pixelSize: Theme.fontSmall
                            }
                            Rectangle {
                                visible: row.place !== ""
                                Layout.preferredWidth: placeText.implicitWidth + 12
                                Layout.preferredHeight: 20
                                radius: Math.min(Theme.radius, 4)
                                color: "transparent"
                                border.width: 1
                                border.color: row.dim
                                Txt {
                                    id: placeText
                                    anchors.centerIn: parent
                                    text: row.place
                                    color: row.dim
                                    font.pixelSize: Theme.fontSmall
                                }
                            }
                        }
                        MouseArea {
                            id: mouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: { root.selectedIndex = row.index; root.keep(); root.activateSelected() }
                        }
                    }
                }
            }
        }
    }
}
