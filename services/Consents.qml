// Consents.qml — what apps were allowed or denied once and for all, as the system keeps it (Settings → Permissions;
// tools/helper/consents.cpp). Read when the page is shown; an answer can be taken back here, never given.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root
    property var list: []                       // [{ table, id, app, allowed }]
    property bool loaded: false
    property string status: ""
    readonly property var words: ({
        screenshot: "Take pictures of the screen", camera: "Use the camera", microphone: "Use the microphone", speakers: "Use the speakers",
        location: "Know where you are", wallpaper: "Change the wallpaper", background: "Run in the background", notification: "Show notifications"
    })
    // by app, then in the order above
    readonly property var sorted: list.slice().sort((a, b) => nameOf(a.app).localeCompare(nameOf(b.app)) || Object.keys(words).indexOf(a.id) - Object.keys(words).indexOf(b.id))

    function entry(app) { return app ? DesktopEntries.byId(app) : null }
    function nameOf(app) {
        const e = entry(app)
        if (e && e.name) return e.name
        const t = String(app || "").split(".").pop()
        return t === "" ? "Programs the system has no name for" : t.charAt(0).toUpperCase() + t.slice(1)
    }
    function iconOf(app) { const e = entry(app); return e && e.icon ? e.icon : String(app) }

    function refresh() { if (!lister.running) lister.running = true }
    function remove(c) {
        if (remover.running) return
        status = ""
        remover.command = [Quickshell.shellPath("bin/zoria-helper"), "consents", "remove", c.table, c.id, c.app]
        remover.running = true
    }

    Process {
        id: lister
        command: [Quickshell.shellPath("bin/zoria-helper"), "consents", "list"]
        stdout: StdioCollector {
            onStreamFinished: { try { root.list = JSON.parse(text); root.loaded = true } catch (e) { root.status = "the permissions could not be read" } }
        }
    }
    Process {
        id: remover
        onExited: root.refresh()
        stderr: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim().replace(/^zoria-helper consents: /, "") }
    }
}
