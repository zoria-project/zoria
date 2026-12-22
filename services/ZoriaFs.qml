// ZoriaFs.qml — shell bridge for bin/zoriafs (FUSE3 Desktop Filesystem, STYX router and Namespaces).
// Keeps the live in-memory tree of /run/user/$UID/zoria (or ZORIA_FS_MOUNT) updated from shell singletons and
// dispatches writes to control files, /styx/send and /peers/<peer>/drop/ back into shell services.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string program: Quickshell.shellPath("bin/zoriafs")
    readonly property string runtimeDir: Quickshell.env("XDG_RUNTIME_DIR") || ("/tmp")
    readonly property string mountDir: (Quickshell.env("ZORIA_FS_MOUNT") || (Quickshell.env("ZORIA_TEST") ? "" : Quickshell.env("REVISH_FS_MOUNT") || Quickshell.env("ZAIAC_FS_MOUNT"))) || (runtimeDir + "/zoria")
    readonly property bool enabled: Quickshell.env("ZORIA_NO_FS") !== "1"
        && (Quickshell.env("ZORIA_TEST") !== "1" || Quickshell.env("ZORIA_FS_MOUNT") !== "")

    property bool mounted: false
    property string lastError: ""
    property var lastPlumb: null
    property var winMap: ({})     // string id -> native toplevel or window id
    // A window keeps the number it was given for as long as it lives: a saved path (win/7/ctl) names the same window
    // while others open and close, and a closed window's number is not handed to the next one.
    property var winIds: new Map()
    property bool sawWindows: false
    // A reload of the shell (a preset switch does a hard one) makes every window a new object, and nothing in the
    // shell's memory outlives it. What was known of each window is kept in a file beside the mount (in the session's
    // runtime directory: gone at logout, as the windows are), and a window gets the number it had by the compositor's
    // own name for it, which outlives the shell (ROADMAP 8.7): Hyprland's address, Wayfire's view id. Only a window the
    // compositor does not name (another compositor, or a Wayfire window off the workspace in front) is known again by
    // looking the same (application and title). The count goes on.
    FileView {
        id: keptFile
        path: root.mountDir + ".windows.json"      // beside the mount, so a mount of one's own has numbers of its own
        blockLoading: true
        printErrors: false
    }
    property int winNext: 1
    property var winKnown: []             // [{ id, app, title, key }] as of the last look
    property string winKept: ""
    Component.onCompleted: {
        startDaemon()
        try {
            const k = JSON.parse(String(keptFile.text()))
            if (k && k.next >= 1) winNext = Number(k.next)
            if (k && Array.isArray(k.known)) winKnown = k.known
        } catch (e) {}
    }
    function keepWindows(known) {
        winKnown = known
        const text = JSON.stringify({ next: winNext, known: known })
        if (text === winKept) return
        winKept = text
        keptFile.setText(text)
    }

    // A missing optional build stays idle until an explicit mount request.
    Process {
        id: probe
        command: ["test", "-x", root.program]
        onExited: code => {
            if (!root.wanted) return
            if (code !== 0) {
                root.lastError = "Missing or non-executable " + root.program + ". Run sh scripts/build-fs.sh"
                return
            }
            proc.command = [root.program, "serve", "--mount", root.mountDir, "--exit-on-eof"]
            proc.running = true
        }
    }

    property bool wanted: false
    property int retryMs: 1000
    function startDaemon() {
        if (!enabled || proc.running || probe.running) return
        wanted = true
        retry.stop()
        lastError = ""
        probe.running = true
    }

    function tell(message) {           // one more command for the daemon (services/Cables.qml)
        if (!proc.running || !mounted) return
        try { proc.write(JSON.stringify(message) + "\n") } catch (e) {}
    }

    function stopDaemon() {
        wanted = false
        retry.stop()
        if (!proc.running) return
        try { proc.write('{"cmd":"quit"}\n') } catch (e) {}
    }

    Process {
        id: proc
        stdout: SplitParser { onRead: line => root.handleEvent(line) }
        stderr: SplitParser { onRead: line => { if (line.trim() !== "") root.lastError = line.trim() } }
        onExited: (code, status) => {
            root.mounted = false
            syncDebounce.stop()
            root.dirtySections = {}
            root.sentSections = {}
            stable.stop()
            // A successful external unmount must stay unmounted.
            if (!root.wanted || (code === 0 && status === 0)) return
            if (!root.lastError) root.lastError = "zoriafs exited (" + code + ")"
            retry.interval = root.retryMs
            root.retryMs = Math.min(30000, root.retryMs * 2)
            retry.restart()
        }
    }
    Timer { id: retry; onTriggered: root.startDaemon() }
    // A daemon that repeatedly dies just after ready must also back off.
    Timer { id: stable; interval: 30000; onTriggered: root.retryMs = 1000 }

    // ------------------------------------------------------------------ state snapshots (shell -> zoriafs)
    // Bound latency even when focus/title changes never stop. Full reconciliation
    // below also picks up changes for services without fine-grained signals.
    property var dirtySections: ({})
    function scheduleSync(keys) {
        if (!mounted || !proc.running) return
        for (const key of keys.split(" ")) dirtySections[key] = true
        if (!syncDebounce.running) syncDebounce.start()
    }
    Timer { id: syncDebounce; interval: 150; onTriggered: root.pushState(Object.assign({}, root.dirtySections)) }
    Timer {
        interval: 4000; running: root.mounted; repeat: true
        onTriggered: { const want = {}; for (const key of root.polledSections) want[key] = true; root.pushState(want) }
    }

    // The compositor's name for a window, which a reload of the shell does not change: "hypr:ADDRESS" or "wf:VIEW", or
    // "" when it gives none (the foreign-toplevel handle is the shell's own and lives only as long as it does).
    function windowKey(obj, app, title) {
        if (!obj || typeof obj !== "object") return ""
        const t = Windows.hypr && Windows.hypr.top ? Windows.hypr.top(obj) : null
        if (t && t.address !== undefined && String(t.address) !== "") return "hypr:" + Windows.hypr.address(t)
        const more = Windows.wayfire && Windows.wayfire.details ? Windows.wayfire.details[app + "\n" + title] : null
        if (more && more.view > 0) return "wf:" + more.view
        return ""
    }
    // the number a window had before the shell's reload, if it is one of those: by its key when the compositor names
    // it, and then never the number of a window it named otherwise (that one looked the same, but was another); a window
    // it does not name, by its look
    function windowWas(before, taken, key, app, title) {
        if (key !== "") {
            const same = before.find(k => !taken.has(k.id) && k.key === key)
            if (same) return same.id
        }
        const like = before.find(k => !taken.has(k.id) && (key === "" || !k.key) && k.app === app && k.title === title)
        return like ? like.id : ""
    }
    function buildWindows() {
        const out = []
        const map = {}
        const list = Windows.windows || []
        const seen = new Set()
        const before = winKnown
        const taken = new Set(Array.from(winIds.values()))
        const now = []
        for (let i = 0; i < list.length; i++) {
            const w = list[i]
            const obj = w.id
            const isObj = obj && typeof obj === "object"
            const title = isObj ? String(obj.title || "") : String(Windows.titles[obj] || "")
            const app = isObj ? String(obj.appId || w.cls || "") : String(w.cls || "")
            const key = windowKey(obj, app, title)
            if (!winIds.has(obj)) {
                const given = windowWas(before, taken, key, app, title) || String(winNext++)
                taken.add(given)
                winIds.set(obj, given)
            }
            const idStr = winIds.get(obj)
            seen.add(obj)
            const focused = isObj && obj.activated !== undefined ? !!obj.activated : obj === Windows.activeId
            const minimized = Windows.isMinimized(obj)
            const ws = (Windows.workspaceOf && isObj && Windows.workspaceOf.get) ? (Windows.workspaceOf.get(obj) || KWin.current) : KWin.current
            map[idStr] = obj
            // a key learned later (Hyprland lists a new window a moment after the window list does) is kept from then
            const had = before.find(k => k.id === idStr)
            now.push({ id: idStr, app: app, title: title, key: key || (had && had.key) || "" })
            // Wayfire's IPC knows the process and the place of the windows in front; the window-list protocol does not
            const more = (Windows.wayfire && Windows.wayfire.details && Windows.wayfire.details[app + "\n" + title]) || null
            out.push({ id: idStr, app: app, title: title, pid: more ? more.pid : 0, ws: ws, geom: more ? more.geom : "", cpu: 0,
                       focused: focused, minimized: minimized, floating: false, pinned: false })
        }
        for (const known of Array.from(winIds.keys())) if (!seen.has(known)) winIds.delete(known)
        // right after a reload the list may still be filling: what was known is only replaced by a list that has windows
        if (now.length > 0) { sawWindows = true; keepWindows(now) }
        else if (sawWindows) keepWindows([])                            // they were here and are all closed: nothing to hand on
        winMap = map
        return out
    }

    // the launcher's panel list, the dock's pins and today's open checklist: the same state the desktop shows
    // STRATA, NOX, SIPHON, LOCKET and TRAWL are programs: open is a window of theirs, however it was opened
    function panelOpen(p) {
        if (!p.external) return Panels.isOpen(p.key)
        const names = [p.app, "zoria-" + p.app, p.label.toLowerCase()]
        return Windows.rawWindows.some(w => names.indexOf(w.cls) >= 0)
    }
    function buildPanels() {
        return (Panels.list || []).map(p => ({ key: String(p.key), label: String(Panels.label(p.key)), glyph: String.fromCodePoint(p.glyph),
                                               hint: String(p.hint || ""), open: panelOpen(p) }))
    }
    function buildPins() {
        return (Pins.current || []).map(k => {
            const e = DesktopEntries.byId ? DesktopEntries.byId(String(k)) : null
            return { id: String(k), name: e ? String(e.name || "") : "" }
        })
    }
    function buildTasks() {
        const day = Journal.today
        const out = Duties.tasksOn(day).filter(t => !t.done).map(t => ({ id: String(t.id), text: String(t.text), day: String(t.day || ""), at: String(t.at || ""), habit: false }))
        return out.concat(Duties.habitsOn(day).filter(h => !h.checks[day]).map(h => ({ id: String(h.id), text: String(h.text), day: "", at: String(h.at || ""), habit: true })))
    }

    property bool clipboardDirty: true
    // The daemon merges sections before dispatching WIRES. Keep changes from one
    // snapshot together and never retain clipboard contents in the delta cache.
    property var sentSections: ({})
    // Changes, not snapshots (ROADMAP 8.4): each message is counted ("seq"). The first after the daemon is ready is
    // whole ("full"); after that only what changed goes, and the daemon asks for a whole one again ("resync") when a
    // count is missing.
    property int stateSeq: 0
    function sendChanges(payload, full) {
        const next = Object.assign({}, sentSections)
        const changed = {}
        for (const key of Object.keys(payload)) {
            const encoded = JSON.stringify(payload[key])
            next[key] = encoded
            if (full || sentSections[key] !== encoded) changed[key] = payload[key]
        }
        if (clipboardDirty) {
            const clipItems = (Clipboard.items || []).slice(0, 25)
            const clipNow = Clipboard.liveText
            const clipHist = clipItems.map(i => String(i.id) + "\t" + String(i.text || "").replace(/\n/g, " ")).join("\n")
            changed.clip = { now: clipNow, history: clipHist }
        }
        if (!Object.keys(changed).length) return
        changed.cmd = "state"
        changed.seq = ++stateSeq
        if (full) changed.full = true
        proc.write(JSON.stringify(changed) + "\n")
        sentSections = next
        clipboardDirty = false
    }

    // Each builder is isolated. A stale window or broken optional service must
    // not block unrelated updates or replace a valid value with empty data.
    function section(key) {
        switch (key) {
        case "preset": return String(Config.presetName || "STANDARD")
        case "workspace": return Number(KWin.current || 1)
        case "desktopMd": return DesktopMd.text()
        case "windows": return buildWindows()
        case "panels": return buildPanels()
        case "pins": return buildPins()
        case "tasks": return buildTasks()
        case "media": {
            const mediaNow = Media.hasTrack ? (Media.label + " [" + (Media.playing ? "playing" : "paused") + "]") : "idle"
            return { now: mediaNow }
        }
        case "audio": {
            const defId = Audio.sink ? Audio.sink.id : -1
            const sinks = (Audio.sinks || []).map(n =>
                String(n.id) + "\t" + (n.id === defId ? "*" : "-") + "\t"
                + Math.round(((n.audio && n.audio.volume) || 0) * 100) + "\t"
                + ((n.audio && n.audio.muted) ? "muted" : "live") + "\t" + String(Audio.label(n) || "")
            ).join("\n")
            const streams = (Audio.streams || []).map(n =>
                String(n.id) + "\t" + Math.round(((n.audio && n.audio.volume) || 0) * 100) + "\t"
                + ((n.audio && n.audio.muted) ? "muted" : "live") + "\t" + String(Audio.label(n) || "")
            ).join("\n")
            return {
                volume: Math.round((Audio.volume || 0) * 100),
                muted: !!Audio.muted,
                micVolume: Math.round((Audio.micVolume || 0) * 100),
                micMuted: !!Audio.micMuted,
                sinks: sinks,
                streams: streams
            }
        }
        case "timers": {
            const items = (Timers.timers || []).map(t => ({
                id: String(t.id),
                label: String(t.label || ""),
                durationMs: Math.round(t.duration || 0),
                endsAtMs: Math.round(t.endsAt || 0),
                leftMs: Math.round(t.left || 0),
                paused: !!t.paused,
                done: !!t.done
            }))
            const laps = (Timers.laps || []).map(l => "lap " + l.n + "\t" + Timers.fmt(l.total, true) + "\t+" + Timers.fmt(l.split, true)).join("\n")
            return {
                items: items,
                sw: {
                    running: !!Timers.swRunning,
                    startedMs: Math.round(Timers.swStarted || 0),
                    accumMs: Math.round(Timers.swAccum || 0),
                    laps: laps
                }
            }
        }
        case "downloads": {
            return (Downloads.jobs || []).map(j => ({
                id: String(j.id),
                status: String(j.status || ""),
                pct: j.pct >= 0 ? Math.round(j.pct * 100) + "%" : "",
                speed: String(j.speed || ""),
                eta: String(j.eta || ""),
                tool: String(j.tool || ""),
                mode: String(j.mode || "auto"),
                title: String(j.title || ""),
                url: String(j.url || ""),
                file: String(j.file || "")
            }))
        }
        case "alerts": {
            const alertsAct = (Alerts.active || []).map(a => String(a.key) + "\t" + String(a.title || "") + "\t" + String(a.text || "")).join("\n")
            const notifsHist = (Notifs.history || []).slice(-20).reverse().map(n => String(n.appName || "system") + "\t" + String(n.summary || "")).join("\n")
            return { active: alertsAct, history: notifsHist }
        }
        case "sonar": {
            const sonarHosts = (Sonar.hosts || []).slice(0, 60).map(h => String(h.prog || "") + "\t" + String(h.ip || "") + "\t" + String(h.host || "")).join("\n")
            const sonarListen = (Sonar.listen || []).slice(0, 40).map(l => String(l.port) + "/" + String(l.proto || "tcp") + "\t" + String(l.prog || "") + "\t" + String(l.verdict || "")).join("\n")
            const fw = Sonar.firewall || {}
            // watching=0: the panel is closed and SONAR reads nothing; hosts and listen are from the last reading
            // (sonar/ctl refresh takes one)
            const sonarFw = "present=" + (fw.present ? "1" : "0") + " active=" + (fw.active ? "1" : "0") + " incoming=" + String(fw.incoming || "")
                + " rules=" + String((fw.rules || []).length) + " watching=" + (Sonar.active ? "1" : "0") + " read=" + (Sonar.ready ? "1" : "0")
            return { notifications: Config.sonarNewHosts, hosts: sonarHosts, listen: sonarListen, firewall: sonarFw }
        }
        case "peers": {
            const peers = (Raven.peers || []).map(p => ({ id: String(p.id || ""), name: String(p.name || ""), addr: String(p.addr || ""), fp: String(p.fp || ""), known: !!p.known }))
            return peers
        }
        case "nox": {
            const noxState = "connected=" + (Nox.connected ? "1" : "0") + " busy=" + (Nox.busy ? "1" : "0") + " mode=" + String(Nox.mode || "") + " model=" + String(Nox.model || "") + " workspace=" + String(Nox.workspace || "") + " to=" + String(Nox.destination || "local")
            return { state: noxState }
        }
        // LOCKET exposes metadata only.
        case "locket": {
            const locketEntries = (Locket.items || []).map(i => String(i.label || "") + "\t" + String(i.site || "") + "\t" + String(i.user || "")).join("\n")
            const locketKeys = (Locket.gpg || []).map(k => "gpg\t" + String(k.fp || "") + "\t" + String(k.uid || "")).concat(
                (Locket.ssh || []).map(k => "ssh\t" + String(k.fp || "") + "\t" + String(k.name || ""))).join("\n")
            return { entries: locketEntries, keys: locketKeys }
        }
        case "strata": {
            // appTotals is a list of {app, s}, the most time first
            const strataToday = (Journal.appTotals || []).map(a => String(a.app) + "\t" + Math.round(a.s / 60) + "m").join("\n")
            return { today: strataToday, note: String(Journal.entry || "") }
        }
        }
    }
    readonly property var allSections: ["preset", "workspace", "desktopMd", "windows", "media", "audio", "timers", "downloads",
                                        "alerts", "sonar", "peers", "nox", "locket", "strata", "panels", "pins", "tasks"]
    // The sections no signal tells of (a window's CPU, SONAR's readings, the day's totals, NOX's model, LOCKET's
    // list, desktop.md that is made of everything): looked at every 4 s. The rest go only when their service says so.
    readonly property var polledSections: ["desktopMd", "windows", "sonar", "nox", "locket", "strata"]
    property string syncError: ""
    function pushState(requested, full) {
        if (!proc.running || !mounted) return
        syncDebounce.stop()
        // nothing named (`zoriafs sync` over IPC) is every section, sent as changes; `full` sends them whole
        const every = full || !requested
        if (every) dirtySections = {}
        else for (const key of Object.keys(requested)) delete dirtySections[key]
        const payload = {}
        const failed = []
        for (const key of every ? allSections : Object.keys(requested)) {
            if (key === "clip") continue
            try { payload[key] = section(key) }
            catch (e) { failed.push(key) }
        }
        try { sendChanges(payload, !!full) }
        catch (e) { failed.push("write") }
        const error = failed.join(", ")
        if (error && syncError !== error) console.warn("ZORIAFS will retry sections:", error)
        syncError = error
    }

    Connections { target: Windows; function onWindowsChanged() { root.scheduleSync("windows desktopMd panels") } function onActiveIdChanged() { root.scheduleSync("windows desktopMd") } }
    Connections { target: KWin; function onCurrentChanged() { root.scheduleSync("workspace windows desktopMd") } }
    Connections { target: Config; function onPresetNameChanged() { root.scheduleSync("preset") } function onSonarNewHostsChanged() { root.scheduleSync("sonar") } }
    Connections {
        target: Clipboard
        function onItemsChanged() { root.clipboardDirty = true; root.scheduleSync("clip") }
        function onLiveTextChanged() { root.clipboardDirty = true; root.scheduleSync("clip") }
    }
    Connections { target: Media; function onLabelChanged() { root.scheduleSync("media desktopMd") } function onPlayingChanged() { root.scheduleSync("media desktopMd") } }
    Connections {
        target: Audio
        function onVolumeChanged() { root.scheduleSync("audio") }
        function onMutedChanged() { root.scheduleSync("audio") }
        function onMicVolumeChanged() { root.scheduleSync("audio") }
        function onMicMutedChanged() { root.scheduleSync("audio") }
        function onNodesChanged() { root.scheduleSync("audio") }
    }
    Connections {
        target: Timers
        function onTimersChanged() { root.scheduleSync("timers") }
        function onSwRunningChanged() { root.scheduleSync("timers") }
        function onLapsChanged() { root.scheduleSync("timers") }
    }
    Connections { target: Downloads; function onJobsChanged() { root.scheduleSync("downloads") } }
    Connections { target: Raven; function onPeersChanged() { root.scheduleSync("peers") } }
    Connections { target: Alerts; function onActiveChanged() { root.scheduleSync("alerts desktopMd") } }
    Connections { target: Notifs; function onHistoryChanged() { root.scheduleSync("alerts desktopMd") } }
    Connections { target: Journal; function onEntryChanged() { root.scheduleSync("strata") } }
    Connections { target: Nox; function onBusyChanged() { root.scheduleSync("nox") } function onConnectedChanged() { root.scheduleSync("nox") } function onModeChanged() { root.scheduleSync("nox") } }
    Connections { target: Panels; function onOpenChanged() { root.scheduleSync("panels") } function onListChanged() { root.scheduleSync("panels") } }
    Connections { target: Pins; function onCurrentChanged() { root.scheduleSync("pins") } }
    Connections { target: Duties; function onTasksChanged() { root.scheduleSync("tasks") } function onHabitsChanged() { root.scheduleSync("tasks") } }

    // ------------------------------------------------------------------ incoming FUSE events (zoriafs -> shell)
    function handleEvent(line) {
        let ev
        try { ev = JSON.parse(line) } catch (e) { return }
        if (!ev || !ev.ev) return
        // FUSE writes optimistically update these fields. Reconcile them even
        // if the shell rejects the request and its local value stays unchanged.
        if (ev.ev === "preset" || ev.ev === "workspace" || ev.ev === "strata_note") {
            delete sentSections[ev.ev === "strata_note" ? "strata" : ev.ev]
            scheduleSync(ev.ev === "strata_note" ? "strata" : ev.ev === "workspace" ? "workspace windows desktopMd" : "preset")
        }
        // Writes that answer (ROADMAP 8.2): an event a write sent carries "ask"; the write waits (at most 2 s) for
        // what came of it. "" is done; anything else is the reason, which the write gets as EINVAL and `why`.
        let why = ""
        try { why = dispatch(ev) || "" } catch (e) { why = String(e) }
        if (ev.ask !== undefined) {
            try { proc.write(JSON.stringify(why === "" ? { cmd: "answer", ask: ev.ask, ok: true }
                                                       : { cmd: "answer", ask: ev.ask, ok: false, why: why }) + "\n") } catch (e) {}
        }
    }

    function dispatch(ev) {
        if (ev.cable) Cables.arrived(String(ev.cable))
        switch (ev.ev) {
        case "cables":
            Cables.answered(ev.ok === true, String(ev.why || ""))
            break
        case "cable_run":
            return Cables.runCommand(String(ev.cable || ""))
        case "ready":
            try { proc.write('{"cmd":"hello","answers":true}\n') } catch (e) {}
            sentSections = {}
            clipboardDirty = true
            stable.restart()
            mounted = true
            lastError = ""
            pushState(null, true)
            break
        case "resync":                      // the daemon missed a count: a whole snapshot again
            sentSections = {}
            clipboardDirty = true
            pushState(null, true)
            break
        case "preset": {
            const p = Settings.presetByName(String(ev.name || ""))
            if (!p) return "no preset " + String(ev.name || "")
            Settings.applyPreset(p)
            break
        }
        case "workspace":
            if (ev.num >= 1) KWin.switchTo(Number(ev.num))
            break
        case "ctl":
            return runCtl(String(ev.line || ""))
        case "win":
            return runWinCmd(String(ev.id || ""), String(ev.cmd || ""))
        case "clip_set":
            Clipboard.setText(String(ev.text || ""))
            break
        case "media":
            return runMediaCmd(String(ev.cmd || ""))
        case "audio":
            delete sentSections["audio"]
            runAudioCmd(ev)
            scheduleSync("audio")
            break
        case "timer":
            delete sentSections["timers"]
            runTimerCmd(ev)
            scheduleSync("timers")
            break
        case "download":
            delete sentSections["downloads"]
            runDownloadCmd(ev)
            scheduleSync("downloads")
            break
        case "alerts":
            runAlertsCmd(String(ev.cmd || ""))
            break
        case "sonar":
            runSonarCmd(String(ev.cmd || ""))
            break
        case "nox":
            runNoxCmd(String(ev.kind || ""), String(ev.text || ""))
            break
        case "locket":
            runLocketCmd(String(ev.cmd || ""))
            break
        case "strata_note":
            Journal.setEntry(String(ev.text || ""))
            break
        case "panel": {
            delete sentSections["panels"]
            const key = String(ev.key || ""), op = String(ev.cmd || "")
            scheduleSync("panels")
            if (!(Panels.list || []).some(p => p.key === key)) return "no panel " + key
            if (Panels.off(key) && op !== "close") return "panel " + key + " is turned off"
            if (op === "open") Panels.setOpen(key, true)
            else if (op === "close") Panels.setOpen(key, false)
            else if (op === "toggle") Panels.toggle(key)
            break
        }
        case "pin": {
            delete sentSections["pins"]
            const id = String(ev.id || ""), op = String(ev.cmd || "")
            if (op === "remove" && !Pins.has(id)) { scheduleSync("pins"); return id + " is not pinned" }
            if (id !== "") {
                if (op === "add") Pins.set(id, true)
                else if (op === "remove") Pins.set(id, false)
                else if (op === "move") Pins.move(id, Number(ev.by) < 0 ? -1 : 1)
            }
            scheduleSync("pins")
            break
        }
        case "task": {
            delete sentSections["tasks"]
            const day = Journal.today
            if (ev.cmd === "add") Duties.addTask(String(ev.text || ""), day)
            else if (ev.cmd === "done") {
                // only what is still open is ticked: removing a file twice does not untick it
                const id = String(ev.id || "")
                const open = Duties.tasks.some(t => t.id === id && !t.done) || Duties.habits.some(h => h.id === id && !h.checks[day])
                if (!open) { scheduleSync("tasks"); return "no open task " + id }
                Duties.toggle(id, day)
            } else if (ev.cmd === "drop") {
                // off the list without a tick (tasks/ctl drop FILE); habits are refused before they get here
                const id = String(ev.id || "")
                if (Duties.tasks.some(t => t.id === id && !t.done)) Duties.remove(id)
            }
            scheduleSync("tasks")
            break
        }
        case "raven_send": {
            const target = String(ev.peer || "")
            const path = String(ev.path || "")
            if (path !== "") {
                const p = (Raven.peers || []).find(x => x.id === target || x.name === target || x.name.toLowerCase() === String(ev.slug || "").toLowerCase())
                if (p) {
                    Raven.pending = [path]
                    Raven.sendTo(p.id)
                } else {
                    Raven.offer([path])
                }
            }
            break
        }
        case "plumb":
            lastPlumb = ev
            if (ev.matched) runPlumb(ev)
            break
        }
    }

    // "" when done, else why not (the write gets EINVAL)
    function runCtl(line) {
        const parts = line.trim().split(/\s+/)
        if (parts.length === 0 || parts[0] === "") return ""
        const cmd = parts[0].toLowerCase()
        const rest = line.trim().slice(parts[0].length).trim()
        if (cmd === "preset" && rest !== "") {
            const p = Settings.presetByName(rest)
            if (!p) return "no preset " + rest
            Settings.applyPreset(p)
        } else if (cmd === "workspace" && rest !== "") {
            const n = parseInt(rest, 10)
            if (n >= 1) KWin.switchTo(n)
        } else if (cmd === "notify" && rest !== "") {
            const bar = rest.indexOf("|")
            const title = bar >= 0 ? rest.slice(0, bar).trim() : "ZORIA"
            const body = bar >= 0 ? rest.slice(bar + 1).trim() : rest
            Quickshell.execDetached(["notify-send", "-a", "ZORIA", "--", title, body])
        } else if (cmd === "lock") {
            ShellLock.lock()
        } else if (cmd === "reload") {
            ShellLock.reload(false)
        } else if (cmd === "panel" && parts.length >= 3) {
            const op = parts[1].toLowerCase(), name = parts[2]
            if (op === "open") Panels.setOpen(name, true)
            else if (op === "close") Panels.setOpen(name, false)
            else if (op === "toggle") Panels.toggle(name)
        } else return "unknown command: " + cmd
        return ""
    }

    // "" when done, else why not (the write gets EINVAL)
    function runWinCmd(id, cmd) {
        const w = winMap[id]
        const verb = cmd.trim().split(/\s+/)[0].toLowerCase()
        if (!w) return "window " + id + " is gone"
        if (verb === "nox") {
            if (Nox.refused("zoriafs")) return "NOX does not take requests from ZORIA"
            Nox.aboutProgramOf(w)
        }
        else if (verb === "focus") Windows.activate(w)
        else if (verb === "minimize") Windows.minimize(w)
        else if (verb === "maximize" && typeof w === "object") w.maximized = true
        else if (verb === "close") Windows.closeWindow(w)
        else return "unknown window command: " + verb
        return ""
    }

    function runMediaCmd(cmd) {
        const c = cmd.trim().toLowerCase()
        if (!Media.active) return "no player"
        if (c === "toggle") Media.toggle()
        else if (c === "play") { if (Media.active && !Media.playing) Media.toggle() }
        else if (c === "pause") { if (Media.active && Media.playing) Media.toggle() }
        else if (c === "next") Media.next()
        else if (c === "prev" || c === "previous") Media.previous()
        return ""
    }

    function runAudioCmd(ev) {
        const cmd = String(ev.cmd || "").toLowerCase()
        const arg = String(ev.arg || "").trim()
        if (cmd === "toggle") Audio.toggleMute()
        else if (cmd === "mute") { if (Audio.ready && !Audio.muted) Audio.toggleMute() }
        else if (cmd === "unmute") { if (Audio.ready && Audio.muted) Audio.toggleMute() }
        else if (cmd === "volume" && arg !== "") {
            const v = parseInt(arg.replace(/%$/, ""), 10)
            if (!isNaN(v)) {
                if (arg.startsWith("+") || arg.startsWith("-")) Audio.step(v / 100)
                else Audio.setVolume(v / 100)
            }
        } else if (cmd === "mic" && arg !== "") {
            const lw = arg.toLowerCase()
            if (lw === "toggle") Audio.toggleMic()
            else if (lw === "mute" || lw === "on") { if (Audio.micReady && !Audio.micMuted) Audio.toggleMic() }
            else if (lw === "unmute" || lw === "off" || lw === "live") { if (Audio.micReady && Audio.micMuted) Audio.toggleMic() }
            else {
                const mv = parseInt(arg.replace(/%$/, ""), 10)
                if (!isNaN(mv)) Audio.setMicVolume(mv / 100)
            }
        } else if (cmd === "sink" && arg !== "") {
            const s = (Audio.sinks || []).find(n => String(n.id) === arg || String(Audio.label(n)).toLowerCase() === arg.toLowerCase())
            if (s) Audio.setDefaultSink(s)
        } else if (cmd === "stream" && arg !== "") {
            const p = arg.split(/\s+/)
            if (p.length >= 2) {
                const st = (Audio.streams || []).find(n => String(n.id) === p[0])
                const sv = parseInt(p[1].replace(/%$/, ""), 10)
                if (st && !isNaN(sv)) Audio.setNodeVolume(st, sv / 100)
            }
        }
    }

    function runTimerCmd(ev) {
        const cmd = String(ev.cmd || "").toLowerCase()
        const id = String(ev.id || "").trim()
        const find = () => (Timers.timers || []).find(t => String(t.id) === id || String(t.label || "").toLowerCase() === id.toLowerCase())
        if (cmd === "add") {
            Timers.addText(String(ev.duration || ""), String(ev.label || ""))
        } else if (cmd === "clear") {
            Timers.clearDone()
        } else if (cmd === "sw") {
            const op = String(ev.op || "").toLowerCase()
            if (op === "toggle") Timers.swToggle()
            else if (op === "lap") Timers.swLap()
            else if (op === "reset") Timers.swReset()
        } else {
            const t = find()
            if (!t) return
            if (cmd === "pause") { if (!t.paused && !t.done) Timers.pause(t) }
            else if (cmd === "resume") { if (t.paused && !t.done) Timers.pause(t) }
            else if (cmd === "toggle") { if (!t.done) Timers.pause(t) }
            else if (cmd === "restart") Timers.restart(t)
            else if (cmd === "plus") {
                const ms = Timers.parseDuration(String(ev.duration || ""))
                if (ms > 0) Timers.plus(t, ms)
            } else if (cmd === "rm") Timers.remove(t)
        }
    }

    function runDownloadCmd(ev) {
        const cmd = String(ev.cmd || "").toLowerCase()
        if (cmd === "add") {
            const from = ev.from !== undefined && String(ev.from) !== "" ? String(ev.from) : undefined
            const to = ev.to !== undefined && String(ev.to) !== "" ? String(ev.to) : undefined
            Downloads.add(String(ev.url || ""), String(ev.mode || "auto"), from, to)
        } else if (cmd === "clear") {
            Downloads.clearFinished()
        } else {
            const id = String(ev.id || "").trim()
            const j = (Downloads.jobs || []).find(x => String(x.id) === id)
            if (!j) return
            if (cmd === "cancel") Downloads.cancel(j)
            else if (cmd === "retry") Downloads.retry(j)
            else if (cmd === "rm") {
                if (Downloads.pending(j)) Downloads.cancel(j)
                else Downloads.forget(j)
            }
        }
    }

    function runAlertsCmd(cmd) {
        const s = cmd.trim()
        if (s.indexOf("notify ") === 0) runCtl(s)
        else if (s.indexOf("ack ") === 0) Alerts.acknowledge(s.slice(4).trim())
        else if (s === "clear") Notifs.clearAll()
    }

    function runSonarCmd(cmd) {
        const parts = cmd.trim().split(/\s+/)
        if (parts.length === 1 && (parts[0] === "mute" || parts[0] === "unmute")) {
            Settings.setConfig("sonarNewHosts", parts[0] === "unmute")
        } else if (parts.length >= 2 && parts[0] === "stage") {
            const ip = parts[1]
            const h = (Sonar.hosts || []).find(x => x.ip === ip)
            Sonar.stage(ip, h ? Sonar.label(h) : ip, Sonar.isBlocked(ip))
        } else if (parts[0] === "open") {
            Panels.setOpen("net", true)
        } else if (parts.length === 1 && parts[0] === "refresh") {
            Sonar.refresh()
        }
    }

    function runNoxCmd(kind, text) {
        if (Nox.refused("zoriafs")) return
        if (kind === "ask") {
            Nox.ask(text)
        } else if (kind === "attach") {
            if (!Nox.refused("files")) Nox.attachPath(text, false)
        } else if (kind === "ctl") {
            const parts = text.split(/\s+/)
            const op = (parts[0] || "").toLowerCase()
            const arg = text.slice(op.length).trim()
            if (op === "mode" && arg !== "") Nox.setMode(arg)
            else if (op === "workspace" && arg !== "") Nox.setWorkspace(arg)
            else if (op === "stop") Nox.stop()
            else if (op === "reset") Nox.reset()
            else if (op === "open") Panels.setOpen("nox", true)
        }
    }

    function runLocketCmd(cmd) {
        const parts = cmd.trim().split(/\s+/)
        const op = (parts[0] || "").toLowerCase()
        const arg = cmd.trim().slice(op.length).trim()
        if ((op === "lock" || op === "unlock" || op === "sign" || op === "verify") && arg !== "") {
            Locket.files(op, [arg])
        } else if (op === "copy" && arg !== "") {
            const item = (Locket.items || []).find(e => e.label === arg)
            if (item) Locket.copy(item)
        } else if (op === "lock-all") {
            Locket.lockAll()
        }
    }

    function runPlumb(ev) {
        const action = String(ev.action || "")
        if (action.startsWith("nox:") && Nox.refused("zoriafs")) return
        const target = String(ev.target || "")
        const extra = String(ev.extra || "")
        if (action === "quicklook:open") QuickLook.open(target)
        else if (action === "open:file" || action === "open:url") Quickshell.execDetached(["xdg-open", target])
        else if (action === "download:add") Downloads.add(target, "auto")
        else if (action === "locket:lock") Locket.files("lock", [target])
        else if (action === "locket:unlock") Locket.files("unlock", [target])
        else if (action === "locket:sign") Locket.files("sign", [target])
        else if (action === "locket:verify") Locket.files("verify", [target])
        else if (action === "nox:attach") { if (!Nox.refused("files")) Nox.attachPath(target, false) }
        else if (action === "nox:ask") Nox.ask(target)
        else if (action === "nox:window") Nox.aboutWindow()
        else if (action === "raven:send") {
            if (extra !== "") {
                const p = (Raven.peers || []).find(x => x.id === extra || x.name.toLowerCase() === extra.toLowerCase())
                if (p) { Raven.pending = [target]; Raven.sendTo(p.id); return }
            }
            Raven.offer([target])
        }
        else if (action === "raven:open") Panels.setOpen("raven", true)
        else if (action === "win:focus") runWinCmd(target, "focus")
        else if (action === "win:close") runWinCmd(target, "close")
        else if (action === "win:minimize") runWinCmd(target, "minimize")
        else if (action === "sonar:stage") runSonarCmd("stage " + target)
        else if (action === "sonar:inspect") Panels.setOpen("net", true)
        else if (action === "clip:set") Clipboard.setText(target)
        else if (action === "alerts:notify") runCtl("notify " + target)
        else if (action === "weles:open") Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/app.sh"), "weles", "--", target])       // FILE or FILE:LINE
        else if (action === "index:show") Icons.openFolder(target, true)       // FILE or FILE:LINE, told apart where the file can be seen
        else if (action === "trawl:search") Panels.run("web", ["--search", target.trim().replace(/\s+/g, " ").slice(0, 500)])
        else if (action === "strata:task") Things.task(String(ev.kind || "text"), target, "")
        else if (action === "scribe:note") Things.note(target, "")
        else if (action === "hourglass:remind") {          // zoria styx --verb remind --extra 25m TEXT; without a time HOURGLASS opens
            if (!Reminders.add(extra, target)) Panels.setOpen("timer", true)
        }
    }
}
