// WayfireWindows.qml — which windows are on the workspace in front, on Wayfire (for the dock's "this desktop only").
// The standard window-list protocol does not say; Wayfire's own IPC does, through the viewport-relative geometry of each
// view. bin/revish-helper wf front-watch prints the list again after every Wayfire event that changes it.
// Loaded only in a Wayfire session (services/Windows.qml).
import QtQuick
import Quickshell
import Quickshell.Io

Scope {
    id: root
    property var front: ({})        // "app-id\ntitle" -> true
    property bool known: false      // until the first answer every window counts as present
    property var rects: []          // the same windows, not minimised: { app, output, x, y, w, h } on their output
    // does a window in front cover any of this rectangle of that output? (the dock's "dodge")
    function covers(output, x, y, w, h) {
        return rects.some(r => (r.output === "" || r.output === output) && !r.app.startsWith("revish-") && r.x < x + w && r.x + r.w > x && r.y < y + h && r.y + r.h > y)
    }

    function onFront(w) {
        if (!known || !w) return true
        return front[String(w.appId) + "\n" + String(w.title)] === true
    }
    Process {
        id: watch
        running: true
        command: [Quickshell.shellPath("bin/revish-helper"), "wf", "front-watch"]
        stdout: SplitParser {
            onRead: line => {
                try {
                    const next = {}
                    const list = JSON.parse(line)
                    for (const v of list) next[v[0] + "\n" + v[1]] = true
                    root.rects = list.filter(v => v.length >= 8 && !v[7] && !String(v[1]).endsWith("\u200b"))
                        .map(v => ({ app: String(v[0]), output: String(v[2]), x: v[3], y: v[4], w: v[5], h: v[6] }))
                    root.front = next
                    root.known = true
                } catch (e) {}
            }
        }
        onExited: { root.known = false; again.restart() }      // Wayfire restarted its IPC: listen again
    }
    Timer { id: again; interval: 2000; onTriggered: watch.running = true }
}
