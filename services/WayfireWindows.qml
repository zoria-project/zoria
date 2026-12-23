// WayfireWindows.qml — which windows are on the workspace in front, on Wayfire (for the dock's "this desktop only").
// The standard window-list protocol does not say; Wayfire's own IPC does, through the viewport-relative geometry of each
// view. bin/zoria-helper wf front-watch prints the list again after every Wayfire event that changes it.
// Loaded only in a Wayfire session (services/Windows.qml).
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland

Scope {
    id: root
    property var front: ({})        // "app-id\ntitle" -> true
    property var frontApps: ({})    // "app-id" -> count of views on the front workspace
    property var lastOnFront: new Map()
    property bool known: false      // until the first answer every window counts as present
    property var rects: []          // the same windows, not minimised: { app, output, x, y, w, h } on their output
    property var details: ({})      // "app-id\ntitle" -> { pid, geom: "x,y WxH", view } of the windows in front (ZORIAFS win/<id>)
    // does a window in front cover any of this rectangle of that output? (the dock's "dodge")
    function covers(output, x, y, w, h) {
        return rects.some(r => (r.output === "" || r.output === output) && !r.app.startsWith("zoria-") && r.x < x + w && r.x + r.w > x && r.y < y + h && r.y + r.h > y)
    }

    function onFront(w) {
        if (!known || !w) return true
        const live = ToplevelManager.toplevels.values
        if (lastOnFront.size > 2 * live.length + 8) for (const x of Array.from(lastOnFront.keys())) if (live.indexOf(x) < 0) lastOnFront.delete(x)
        const app = String(w.appId)
        const key = app + "\n" + String(w.title)
        if (front[key] === true) { lastOnFront.set(w, true); return true }
        // A window whose title just changed (e.g. Spotify changing track) temporarily disagrees with front-watch
        // until the Wayfire IPC event catches up. Never drop it from the dock while its app still has an unclaimed
        // view on the front workspace.
        const count = frontApps[app] || 0
        if (count <= 0) { lastOnFront.set(w, false); return false }
        const peers = ToplevelManager.toplevels.values.filter(t => String(t.appId) === app)
        if (peers.length <= count) { lastOnFront.set(w, true); return true }
        const claimed = peers.filter(t => t !== w && front[app + "\n" + String(t.title)] === true).length
        if (claimed < count && lastOnFront.get(w) === true) return true
        lastOnFront.set(w, false)
        return false
    }
    // where each window is: "app-id\ntitle" -> workspace number (0 = on every one). Asked only while something shows it
    // (the window list), so nothing runs for it otherwise.
    property bool wantPlaces: false
    property var places: ({})
    function workspaceLabel(w) {
        if (!w) return ""
        const n = places[String(w.appId) + "\n" + String(w.title)]
        return n === undefined ? "" : n === 0 ? "all" : String(n)
    }
    Process {
        running: root.wantPlaces
        command: [Quickshell.shellPath("bin/zoria-helper"), "wf", "where-watch"]
        stdout: SplitParser {
            onRead: line => {
                try {
                    const next = {}
                    for (const v of JSON.parse(line)) next[String(v[0]) + "\n" + String(v[1])] = v[2]
                    root.places = next
                } catch (e) {}
            }
        }
    }
    function focus(w) {
        if (!w) return
        Quickshell.execDetached([Quickshell.shellPath("bin/zoria-helper"), "wf", "focus", String(w.appId || ""), String(w.title || "")])
    }
    Process {
        id: watch
        running: true
        command: [Quickshell.shellPath("bin/zoria-helper"), "wf", "front-watch"]
        stdout: SplitParser {
            onRead: line => {
                try {
                    const next = {}
                    const apps = {}
                    const list = JSON.parse(line)
                    for (const v of list) {
                        const a = String(v[0])
                        next[a + "\n" + String(v[1])] = true
                        apps[a] = (apps[a] || 0) + 1
                    }
                    root.rects = list.filter(v => v.length >= 8 && !v[7] && !String(v[1]).endsWith("\u200b"))
                        .map(v => ({ app: String(v[0]), output: String(v[2]), x: v[3], y: v[4], w: v[5], h: v[6] }))
                    root.frontApps = apps
                    const more = {}
                    for (const v of list)
                        if (v.length >= 7) more[String(v[0]) + "\n" + String(v[1])] = {
                            pid: v.length >= 9 && v[8] > 0 ? v[8] : 0,
                            geom: v[5] > 0 && v[6] > 0 ? v[3] + "," + v[4] + " " + v[5] + "x" + v[6] : "",
                            view: v.length >= 10 && v[9] > 0 ? v[9] : 0     // Wayfire's id: ZORIAFS keeps a window's number by it
                        }
                    // two views that look the same are not told apart by their look: neither is named by its id
                    const twice = {}
                    for (const v of list) { const k = String(v[0]) + "\n" + String(v[1]); twice[k] = (twice[k] || 0) + 1 }
                    for (const k in twice) if (twice[k] > 1 && more[k]) more[k].view = 0
                    root.details = more
                    root.front = next
                    root.known = true
                } catch (e) {}
            }
        }
        onExited: { root.known = false; again.restart() }      // Wayfire restarted its IPC: listen again
    }
    Timer { id: again; interval: 2000; onTriggered: watch.running = true }
}
