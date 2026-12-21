//@ pragma NativeTextRendering
// app.qml — one of the shell's applications in a process of its own (services/Panels.qml, "hosted"; ROADMAP 22):
//   ZORIA_APP=notes qs -p app.qml
// The same panel the shell used to build inside itself, with only the services it touches. The shell starts it, asks it to
// close over IPC (so it saves first) and learns from its exit that it is gone; a crash here takes nothing else down.
import QtQuick
import Quickshell
import Quickshell.Io
import qs.services
import qs.modules.panels

ShellRoot {
    readonly property string app: HostLook.applied ? Panels.hostKey : ""
    LazyLoader { active: app === "notes"; NotesPanel {} }             // SCRIBE
    LazyLoader { active: app === "media"; MediaPanel {} }             // TAPEDECK
    LazyLoader { active: app === "strata"; StrataPanel {} }           // STRATA: reads the day the shell records
    LazyLoader { active: app === "sched"; SchedPanel {} }             // ALMANAC
    LazyLoader { active: app === "cfg"; SettingsPanel {} }            // Settings: changes go to the shell (services/Settings.qml)
    // these four show what the shell holds and send it their clicks (services/HostedMirror.qml; ROADMAP Open work 7.4)
    LazyLoader { active: app === "timer"; TimerPanel {} }             // HOURGLASS: the countdowns run in the shell
    LazyLoader { active: app === "dl"; DownloadsPanel {} }            // SIPHON: the queue and its downloaders are the shell's
    LazyLoader { active: app === "net"; NetPanel {} }                 // SONAR: the shell reads, warns and asks pkexec
    LazyLoader { active: app === "raven"; RavenPanel {} }             // RAVEN: the engine is the shell's
    IpcHandler {
        target: "app"
        function close(): void { Qt.quit() }
        function hide(): void { Panels.hostHidden = true }
        function reveal(): void { Panels.setOpen(Panels.hostKey, true); Panels.activated(Panels.hostKey) }      // not "show": qs ipc has a command of that name
        function key(): string { return Panels.hostKey }
        // Settings: turn to a page, and the page it shows
        function page(domain: string): void { Settings.openDomain(domain) }
        function shown(): string { return Settings.shownPage }
        // for tests: a change made in the window, and what the window holds
        function set(id: string, value: string): bool { const item = Settings.schema.find(i => Settings.id(i) === id); if (!item) return false; Settings.set(item, JSON.parse(decodeURIComponent(value))); return true }
        function get(id: string): string { const item = Settings.schema.find(i => Settings.id(i) === id); return item ? JSON.stringify(Settings.get(item)) : "" }
        // TAPEDECK's cover: "color" or "mono" (what its COLOR / MONO button switches); anything else only asks
        // STRATA: what played, looked through: "order", "song", "artist", or "" for the day itself; and the words to find by
        function strataMode(mode: string): string { if (mode === "day" || mode === "week") Journal.strataMode = mode; return Journal.strataMode }
        function plays(mode: string, filter: string): string { Journal.playsMode = mode; Journal.playsFilter = filter; return JSON.stringify(Journal.playRows(Journal.view.music || [], mode || "order", filter)) }
        // HOURGLASS, SIPHON, SONAR, RAVEN: what this application shows of the shell's state, and a click as its panel makes
        // it (sent on to the shell; tests/hosted_apps_more.py). `args` is a JSON list, URI-encoded (qs ipc splits at commas).
        function held(): string { const m = mirrored(); return m ? JSON.stringify(m.state) : "" }
        function act(fn: string, args: string): bool {
            const m = mirrored()
            if (!m || m.acts.indexOf(fn) < 0) return false
            const a = JSON.parse(decodeURIComponent(args || "%5B%5D"))
            if (fn === "clearPending") { Raven.pending = []; return true }
            m.svc[fn].apply(m.svc, a)
            return true
        }
        function cover(how: string): string { if (how === "mono" || how === "color") Media.colorArt = how === "color"; return Media.colorArt ? "color" : "mono" }
    }
    function mirrored() {
        const k = Panels.hostKey
        return k === "timer" ? { svc: Timers, state: { timers: Timers.timers, swRunning: Timers.swRunning, laps: Timers.laps }, acts: ["swToggle", "swLap", "swReset", "addText", "clearDone"] }
             : k === "dl" ? { svc: Downloads, state: { jobs: Downloads.jobs.map(j => ({ id: j.id, url: j.url, status: j.status, tool: j.tool })), pendingUrl: Downloads.pendingUrl }, acts: ["add", "clearFinished"] }
             : k === "net" ? { svc: Sonar, state: { ready: Sonar.ready, hosts: Sonar.hosts.length, selected: Sonar.selected, staged: Sonar.staged.map(x => x.ip) }, acts: ["stage", "unstage", "revert"] }
             : k === "raven" ? { svc: Raven, state: { running: Raven.running, me: Raven.me, pending: Raven.pending, peers: Raven.peers.length }, acts: ["add", "clearPending"] }
             : null
    }
    Component.onCompleted: if (Panels.hostKey === "") Qt.quit()
    // It belongs to one shell: when that shell is gone (a crash, a logout) so is this, or the next shell would start a second.
    Process {
        running: (Quickshell.env("ZORIA_SHELL_PID") || "") !== ""
        command: ["tail", "--pid=" + Quickshell.env("ZORIA_SHELL_PID"), "-f", "/dev/null"]
        onExited: Qt.quit()
    }
}
