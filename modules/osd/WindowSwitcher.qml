// WindowSwitcher.qml — the classic Alt+Tab as a vertical list in the middle of the screen: one line per window of this
// workspace (TASKS lists those of all of them), its icon and title, most recently used first, so one tap goes to the
// previous window. Alt+Tab steps down, Alt+Shift+Tab up, letting go of Alt switches, Esc leaves things as they were.
//
// The compositor's key binding sends every step (`switch:next` / `switch:prev`): it takes Alt+Tab before any client sees
// it. Letting go of Alt is learned three ways, because the list only gets the keyboard a moment after it opens:
//   1. the list has the keyboard focus and sees Alt released (the usual case);
//   2. Wayfire's IPC reports a modifier change while the list does not have the keyboard yet: that was Alt going up;
//   3. two modifier changes just before the list opened: Alt went down and up again before the step arrived (a quick tap).
// Without Wayfire's events (another compositor binding these actions) a list that hears nothing switches by itself.
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]
    visible: open
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    WlrLayershell.namespace: "zoria-switcher"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: open ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    property bool open: false
    property var list: []
    property int index: 0
    property bool heldSeen: false          // a key event showed Alt down
    property var modTimes: []              // Wayfire: the times of the last modifier changes
    readonly property int rowH: 40
    readonly property int maxRows: Math.max(3, Math.floor((height - 160) / rowH))

    function step(d) {
        if (!open) {
            const l = Windows.byRecency(Windows.here(Windows.windows))
            if (l.length === 0) return
            list = l
            // one tap goes to the previous window; where none of them has the focus, to the last one used here
            index = d < 0 ? l.length - 1 : l[0].id === Windows.whereYouAre() ? Math.min(1, l.length - 1) : 0
            heldSeen = false
            open = true
            keys.forceActiveFocus()
            const now = Date.now(), recent = modTimes.filter(t => now - t < 600)
            if (recent.length >= 2 && now - recent[recent.length - 1] < 150) quick.restart()       // case 3
        } else {
            index = (index + d + list.length) % list.length
        }
        if (!watcher.running) idle.restart()
    }
    function commit() {
        if (!open) return
        pending = list[index] || null
        open = false
        later.restart()            // after the list has given the keyboard back: the compositor then refocuses the old window first
    }
    property var pending: null
    Timer { id: later; interval: 80; onTriggered: { if (root.pending) Windows.activate(root.pending.id); root.pending = null } }
    function cancel() { open = false }
    Connections { target: Ui; function onSwitchStep(d) { root.step(d) } }
    Timer { id: idle; interval: root.heldSeen ? 5000 : 900; onTriggered: root.commit() }
    Timer { id: quick; interval: 60; onTriggered: root.commit() }
    readonly property bool focused: keys.activeFocus        // true once the list's window has the keyboard
    Process {
        id: watcher
        running: Compositor.wayfire
        command: [Quickshell.shellPath("bin/zoria-helper"), "wf", "watch", "keyboard-modifier-state-changed"]
        stdout: SplitParser {
            onRead: data => {
                if (data.indexOf("keyboard-modifier-state-changed") < 0) return
                root.modTimes = root.modTimes.slice(-5).concat([Date.now()])
                if (root.open && !root.focused) root.commit()                   // case 2
            }
        }
    }

    function entryOf(w) { return DesktopEntries.byId(w.cls) || DesktopEntries.heuristicLookup(w.cls) }
    function iconOf(w) {
        Config.iconRevision
        const e = entryOf(w)
        for (const n of [e ? e.icon : "", w.cls, w.cls.split(".").pop()]) {
            if (!n) continue
            try { const p = Quickshell.iconPath(String(n), true); if (p) return p } catch (err) {}
        }
        return ""
    }
    function nameOf(w) { const e = entryOf(w); return e ? e.name : w.cls }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onPressed: root.cancel() }
    FocusScope {
        id: keys
        anchors.fill: parent
        focus: true
        Keys.onPressed: ev => {
            if ((ev.modifiers & Qt.AltModifier) || ev.key === Qt.Key_Alt) { root.heldSeen = true; if (idle.running) idle.restart() }
            if (ev.key === Qt.Key_Escape) root.cancel()
            else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) root.commit()
            else if (ev.key === Qt.Key_Backtab || ev.key === Qt.Key_Up || (ev.key === Qt.Key_Tab && (ev.modifiers & Qt.ShiftModifier))) root.step(-1)
            else if (ev.key === Qt.Key_Tab || ev.key === Qt.Key_Down) root.step(1)
            else return
            ev.accepted = true
        }
        Keys.onReleased: ev => {
            if (ev.key === Qt.Key_Alt || ev.key === Qt.Key_Meta) { root.commit(); ev.accepted = true; return }
            if (ev.modifiers & Qt.AltModifier) { root.heldSeen = true; if (idle.running) idle.restart() }
        }
    }

    Box {
        id: panel
        anchors.centerIn: parent
        width: Math.min(root.width - 80, 460)
        height: Math.min(root.list.length, root.maxRows) * root.rowH + 2 * Theme.pad + 4
        color: Theme.glassOverlay
        border.color: Theme.line
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }
        ListView {
            id: view
            anchors.fill: parent
            anchors.margins: Theme.pad + 2
            clip: true
            interactive: false
            model: root.list
            currentIndex: root.index
            highlightFollowsCurrentItem: true
            highlightMoveDuration: 0
            delegate: Rectangle {
                id: item
                required property var modelData
                required property int index
                readonly property bool chosen: index === root.index
                width: view.width
                height: root.rowH
                radius: Math.min(Theme.radius, 6)
                color: chosen ? Theme.accent : hover.containsMouse ? Theme.bgAlt : "transparent"
                AppIcon {
                    id: icon
                    x: 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: 28; height: 28
                    source: root.iconOf(item.modelData)
                    fallbackText: root.nameOf(item.modelData)
                    ink: item.chosen ? Theme.onAccent : Theme.fg
                }
                Txt {
                    anchors.left: icon.right
                    anchors.leftMargin: 10
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    text: String((item.modelData.id && item.modelData.id.title) || root.nameOf(item.modelData))
                    color: item.chosen ? Theme.onAccent : Theme.fg
                    font.bold: item.chosen
                    opacity: Windows.isMinimized(item.modelData.id) && !item.chosen ? 0.6 : 1
                }
                MouseArea {
                    id: hover
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: { root.index = item.index; root.commit() }
                }
            }
        }
    }
}
