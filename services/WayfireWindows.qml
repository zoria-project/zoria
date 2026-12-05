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
                    for (const v of JSON.parse(line)) next[v[0] + "\n" + v[1]] = true
                    root.front = next
                    root.known = true
                } catch (e) {}
            }
        }
        onExited: { root.known = false; again.restart() }      // Wayfire restarted its IPC: listen again
    }
    Timer { id: again; interval: 2000; onTriggered: watch.running = true }
}
