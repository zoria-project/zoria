// LabwcWindows.qml — which windows are on the workspace in front, on labwc (for the dock's "this desktop only").
// labwc tells nobody which workspace a window is on: the window-list protocol has no workspaces and its outputs do not
// change with them, and there is no IPC. But labwc only ever activates a window on the workspace in front (switching to
// an empty one deactivates the last; switching back activates the top window there), so the shell learns each window's
// workspace as it goes: a new window opens on the workspace in front, and a window that is activated, or stays active
// while the workspace changes under it (Send to desktop follows the window), is on the one in front. Nothing is
// switched to find out. A window not seen active since the shell started counts as present everywhere.
// Loaded only in a labwc session (services/Windows.qml); KWin.current comes from bin/revish-workspaces watch.
import QtQuick
import Quickshell
import Quickshell.Wayland

Scope {
    id: root
    property var place: new Map()                 // toplevel -> workspace number

    function onFront(w) {
        if (!w || w.minimized) return true
        const n = place.get(w)
        return n === undefined || n === KWin.current
    }
    property bool wantPlaces: false
    function workspaceLabel(w) { const n = place.get(w); return n === undefined ? "" : String(n) }
    function learn(w) {
        if (!w) return
        const next = new Map(place)
        next.set(w, KWin.current)
        for (const t of next.keys()) if (ToplevelManager.toplevels.values.indexOf(t) < 0) next.delete(t)   // closed ones
        place = next
    }

    // The activation and the workspace come from two different clients, so give the workspace a moment to arrive.
    Timer {
        id: settle
        interval: 200
        property var fresh: []
        onTriggered: {
            for (const w of fresh) root.learn(w)
            fresh = []
            const a = ToplevelManager.activeToplevel
            if (a && a.activated) root.learn(a)
        }
    }
    function soon(w) { if (w) settle.fresh = settle.fresh.concat([w]); settle.restart() }

    property var known: []
    Connections {
        target: ToplevelManager.toplevels
        function onValuesChanged() {
            const now = ToplevelManager.toplevels.values
            if (root.known.length > 0) for (const w of now) if (root.known.indexOf(w) < 0) root.soon(w)   // opened just now
            root.known = now.slice()
        }
    }
    Connections {
        target: ToplevelManager
        function onActiveToplevelChanged() { root.soon(null) }
    }
    Connections {
        target: KWin
        function onCurrentChanged() { root.soon(null) }
    }
    Component.onCompleted: known = ToplevelManager.toplevels.values.slice()
}
