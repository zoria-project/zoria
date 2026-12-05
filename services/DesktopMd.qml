// DesktopMd.qml — the desktop as NOX reads it (PRESETS D40): a short markdown page made fresh for each request (Nox.send):
// the time, the workspaces, the windows, the critical warnings, the last notifications and what is playing, then the
// actions the agent may ask for, as a ```revish``` block of ids. An action runs only after the user's click in the panel
// (the engine asks), and only from this list: never a shell command (`cmd:`), the session (lock, log out), a reload, a
// recording, or the shell's internal gestures. Nothing here is sent anywhere but to the local engine.
pragma Singleton
import QtQuick
import Quickshell
import qs.config

Singleton {
    id: root

    // what an action id may not start with or be: shell commands, the session, a reload, recordings, gestures, NOX itself
    readonly property var refused: ["cmd:", "rec:", "switch:", "fkey:", "nox:", "ui:session", "ui:reload", "ui:winmenu", "bug:report"]
    readonly property var actions: {
        const out = Shortcuts.actions.filter(a => !refused.some(r => a.id === r || a.id.startsWith(r)))
        for (let n = 1; n <= KWin.count; n++) out.push({ id: "workspace:" + n, label: "go to workspace " + n })
        return out
    }
    function allows(id) { return actions.some(a => a.id === id) }
    function label(id) { const a = actions.find(x => x.id === id); return a ? a.label : id }
    function run(id) {
        if (!allows(id)) return false
        if (id.startsWith("workspace:")) KWin.switchTo(parseInt(id.slice(10), 10))
        else Shortcuts.run(id)
        return true
    }

    function line(s) { return String(s || "").replace(/[\r\n]+/g, " ").trim() }
    function text() {
        const out = []
        out.push("# desktop · " + Qt.formatDateTime(new Date(), "yyyy-MM-dd HH:mm") + " · " + Compositor.backend)
        out.push("")
        out.push("## workspaces")
        out.push("- " + KWin.current + " of " + KWin.count + " in front")
        out.push("")
        out.push("## windows")
        const wins = Windows.byRecency(Windows.windows)
        if (wins.length === 0) out.push("- (none)")
        for (const w of wins.slice(0, 20)) {
            const id = w && w.id !== undefined ? w.id : w                   // KDE: the list holds ids
            const native = id && typeof id === "object"
            const title = line(native ? id.title : (Windows.titles[id] || ""))
            const app = line((w && w.cls) || (native ? id.appId : Windows.classes[id]) || "")
            out.push("- [" + (id === Windows.activeId ? "x" : " ") + "] " + (app || "?") + (title ? " — \"" + title + "\"" : "")
                     + (Windows.isMinimized(id) ? " (minimized)" : ""))
        }
        out.push("")
        out.push("## warnings")
        if (Alerts.active.length === 0) out.push("- (none)")
        for (const a of Alerts.active) out.push("- " + line(a.title) + ": " + line(a.text) + (Alerts.acknowledged[a.key] ? " (acknowledged)" : ""))
        out.push("")
        out.push("## notifications" + (Notifs.dnd ? " (do not disturb)" : ""))
        const notes = Notifs.history.slice(-5).reverse()
        if (notes.length === 0) out.push("- (none)")
        for (const n of notes) out.push("- " + line(n.appName || "?") + ": " + line(n.summary) + (n.body ? " — " + line(n.body).slice(0, 120) : ""))
        if (Media.hasTrack) {
            out.push("")
            out.push("## playing")
            out.push("- " + line(Media.label) + (Media.playing ? "" : " (paused)"))
        }
        out.push("")
        out.push("## actions you may ask for (the user approves each)")
        out.push("```revish")
        for (const a of actions) out.push(a.id + "  # " + a.label)
        out.push("```")
        return out.join("\n") + "\n"
    }
}
