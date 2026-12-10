// ZaiacFs.qml — shell bridge for bin/zaiacfs (Plan 9 FUSE3 Desktop Filesystem, Object Plumber and Namespaces).
// Keeps the live in-memory tree of /run/user/$UID/zaiac (or REVISH_FS_MOUNT) updated from shell singletons and
// dispatches writes to control files, /plumb and /peers/<peer>/drop/ back into shell services.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string program: Quickshell.shellPath("bin/zaiacfs")
    readonly property string runtimeDir: Quickshell.env("XDG_RUNTIME_DIR") || ("/tmp")
    readonly property string mountDir: Quickshell.env("REVISH_FS_MOUNT") || (runtimeDir + "/zaiac")
    readonly property bool enabled: Quickshell.env("REVISH_NO_FS") !== "1"
        && (Quickshell.env("REVISH_TEST") !== "1" || Quickshell.env("REVISH_FS_MOUNT") !== "")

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
    // runtime directory: gone at logout, as the windows are), and a window that looks the same (application and title) gets the number
    // it had; the count goes on.
    FileView {
        id: keptFile
        path: root.mountDir + ".windows.json"      // beside the mount, so a mount of one's own has numbers of its own
        blockLoading: true
        printErrors: false
    }
    property int winNext: 1
    property var winKnown: []             // [{ id, app, title }] as of the last look
    property string winKept: ""
    Component.onCompleted: {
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

    // Check that bin/zaiacfs exists before starting; a fresh checkout without fuse3 simply stays idle.
    Process {
        id: probe
        running: root.enabled
        command: ["test", "-x", root.program]
        onExited: code => { if (code === 0) startDaemon() }
    }

    function startDaemon() {
        if (!enabled || proc.running) return
        proc.command = [program, "serve", "--mount", mountDir, "--exit-on-eof"]
        proc.running = true
    }

    function stopDaemon() {
        if (!proc.running) return
        try { proc.write('{"cmd":"quit"}\n') } catch (e) {}
    }

    Process {
        id: proc
        stdout: SplitParser { onRead: line => root.handleEvent(line) }
        stderr: SplitParser { onRead: line => { if (line.trim() !== "") root.lastError = line.trim() } }
        onExited: code => {
            root.mounted = false
            if (code !== 0 && root.enabled) retry.restart()
        }
    }
    Timer { id: retry; interval: 5000; onTriggered: if (root.enabled && !proc.running) root.startDaemon() }

    // ------------------------------------------------------------------ state snapshots (shell -> zaiacfs)
    function scheduleSync() { if (mounted && proc.running) syncDebounce.restart() }
    Timer { id: syncDebounce; interval: 150; onTriggered: root.pushState() }
    Timer { interval: 4000; running: root.mounted; repeat: true; onTriggered: root.pushState() }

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
            if (!winIds.has(obj)) {
                const isO = obj && typeof obj === "object"
                const t = isO ? String(obj.title || "") : String(Windows.titles[obj] || "")
                const a = isO ? String(obj.appId || w.cls || "") : String(w.cls || "")
                const was = before.find(k => !taken.has(k.id) && k.app === a && k.title === t)
                const given = was ? was.id : String(winNext++)
                taken.add(given)
                winIds.set(obj, given)
            }
            const idStr = winIds.get(obj)
            seen.add(obj)
            const isObj = obj && typeof obj === "object"
            const title = isObj ? String(obj.title || "") : String(Windows.titles[obj] || "")
            const app = isObj ? String(obj.appId || w.cls || "") : String(w.cls || "")
            const focused = isObj && obj.activated !== undefined ? !!obj.activated : obj === Windows.activeId
            const minimized = Windows.isMinimized(obj)
            const ws = (Windows.workspaceOf && isObj && Windows.workspaceOf.get) ? (Windows.workspaceOf.get(obj) || KWin.current) : KWin.current
            map[idStr] = obj
            now.push({ id: idStr, app: app, title: title })
            out.push({ id: idStr, app: app, title: title, pid: 0, ws: ws, geom: "", cpu: 0, focused: focused, minimized: minimized, floating: false, pinned: false })
        }
        for (const known of Array.from(winIds.keys())) if (!seen.has(known)) winIds.delete(known)
        // right after a reload the list may still be filling: what was known is only replaced by a list that has windows
        if (now.length > 0) { sawWindows = true; keepWindows(now) }
        else if (sawWindows) keepWindows([])                            // they were here and are all closed: nothing to hand on
        winMap = map
        return out
    }

    // the launcher's panel list, the dock's pins and today's open checklist: the same state the desktop shows
    function buildPanels() {
        return (Panels.list || []).map(p => ({ key: String(p.key), label: String(Panels.label(p.key)), glyph: String.fromCodePoint(p.glyph),
                                               hint: String(p.hint || ""), open: Panels.isOpen(p.key) }))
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

    function pushState() {
        if (!proc.running || !mounted) return
        const clipItems = (Clipboard.items || []).slice(0, 25)
        const clipNow = clipItems.length > 0 ? String(clipItems[0].text || "") : ""
        const clipHist = clipItems.map(i => String(i.id) + "\t" + String(i.text || "").replace(/\n/g, " ")).join("\n")
        const mediaNow = Media.hasTrack ? (Media.label + " [" + (Media.playing ? "playing" : "paused") + "]") : "idle"
        const alertsAct = (Alerts.active || []).map(a => String(a.key) + "\t" + String(a.title || "") + "\t" + String(a.text || "")).join("\n")
        const notifsHist = (Notifs.history || []).slice(-20).reverse().map(n => String(n.appName || "system") + "\t" + String(n.summary || "")).join("\n")
        const sonarHosts = (Sonar.hosts || []).slice(0, 60).map(h => String(h.prog || "") + "\t" + String(h.ip || "") + "\t" + String(h.host || "")).join("\n")
        const sonarListen = (Sonar.listen || []).slice(0, 40).map(l => String(l.port) + "/" + String(l.proto || "tcp") + "\t" + String(l.prog || "") + "\t" + String(l.verdict || "")).join("\n")
        const fw = Sonar.firewall || {}
        const sonarFw = "present=" + (fw.present ? "1" : "0") + " active=" + (fw.active ? "1" : "0") + " incoming=" + String(fw.incoming || "") + " rules=" + String((fw.rules || []).length)
        const peers = (Raven.peers || []).map(p => ({ id: String(p.id || ""), name: String(p.name || ""), addr: String(p.addr || ""), fp: String(p.fp || ""), known: !!p.known }))
        const noxState = "connected=" + (Nox.connected ? "1" : "0") + " busy=" + (Nox.busy ? "1" : "0") + " mode=" + String(Nox.mode || "") + " model=" + String(Nox.model || "") + " workspace=" + String(Nox.workspace || "") + " to=" + String(Nox.destination || "local")
        // LOCKET exposes metadata only — never raw secrets!
        const locketEntries = (Locket.items || []).map(i => String(i.label || "") + "\t" + String(i.site || "") + "\t" + String(i.user || "")).join("\n")
        const locketKeys = (Locket.gpg || []).map(k => "gpg\t" + String(k.fp || "") + "\t" + String(k.uid || "")).concat(
            (Locket.ssh || []).map(k => "ssh\t" + String(k.fp || "") + "\t" + String(k.name || ""))).join("\n")
        const totals = Journal.appTotals || {}
        const strataToday = Object.keys(totals).sort((a, b) => totals[b] - totals[a]).map(k => k + "\t" + Math.round(totals[k] / 60) + "m").join("\n")

        const payload = {
            cmd: "state",
            preset: String(Config.presetName || "STANDARD"),
            workspace: Number(KWin.current || 1),
            desktopMd: DesktopMd.text(),
            windows: buildWindows(),
            clip: { now: clipNow, history: clipHist },
            media: { now: mediaNow },
            alerts: { active: alertsAct, history: notifsHist },
            sonar: { hosts: sonarHosts, listen: sonarListen, firewall: sonarFw },
            peers: peers,
            nox: { state: noxState },
            locket: { entries: locketEntries, keys: locketKeys },
            strata: { today: strataToday, note: String(Journal.entry || "") },
            panels: buildPanels(),
            pins: buildPins(),
            tasks: buildTasks()
        }
        try { proc.write(JSON.stringify(payload) + "\n") } catch (e) {}
    }

    Connections { target: Windows; function onWindowsChanged() { root.scheduleSync() } function onActiveIdChanged() { root.scheduleSync() } }
    Connections { target: KWin; function onCurrentChanged() { root.scheduleSync() } }
    Connections { target: Config; function onPresetNameChanged() { root.scheduleSync() } }
    Connections { target: Media; function onLabelChanged() { root.scheduleSync() } function onPlayingChanged() { root.scheduleSync() } }
    Connections { target: Raven; function onPeersChanged() { root.scheduleSync() } }
    Connections { target: Alerts; function onActiveChanged() { root.scheduleSync() } }
    Connections { target: Panels; function onOpenChanged() { root.scheduleSync() } function onListChanged() { root.scheduleSync() } }
    Connections { target: Pins; function onCurrentChanged() { root.scheduleSync() } }
    Connections { target: Duties; function onTasksChanged() { root.scheduleSync() } function onHabitsChanged() { root.scheduleSync() } }

    // ------------------------------------------------------------------ incoming FUSE events (zaiacfs -> shell)
    function handleEvent(line) {
        let ev
        try { ev = JSON.parse(line) } catch (e) { return }
        if (!ev || !ev.ev) return
        switch (ev.ev) {
        case "ready":
            mounted = true
            lastError = ""
            pushState()
            break
        case "preset": {
            const p = Settings.presetByName(String(ev.name || ""))
            if (p) Settings.applyPreset(p)
            break
        }
        case "workspace":
            if (ev.num >= 1) KWin.switchTo(Number(ev.num))
            break
        case "ctl":
            runCtl(String(ev.line || ""))
            break
        case "win":
            runWinCmd(String(ev.id || ""), String(ev.cmd || ""))
            break
        case "clip_set":
            Quickshell.execDetached(["sh", "-c", 'printf %s "$1" | wl-copy', "sh", String(ev.text || "")])
            break
        case "media":
            runMediaCmd(String(ev.cmd || ""))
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
            const key = String(ev.key || ""), op = String(ev.cmd || "")
            if (!(Panels.list || []).some(p => p.key === key)) break
            if (op === "open") Panels.setOpen(key, true)
            else if (op === "close") Panels.setOpen(key, false)
            else if (op === "toggle") Panels.toggle(key)
            scheduleSync()
            break
        }
        case "pin": {
            const id = String(ev.id || ""), op = String(ev.cmd || "")
            if (id === "") break
            if (op === "add") Pins.set(id, true)
            else if (op === "remove") Pins.set(id, false)
            else if (op === "move") Pins.move(id, Number(ev.by) < 0 ? -1 : 1)
            scheduleSync()
            break
        }
        case "task": {
            const day = Journal.today
            if (ev.cmd === "add") Duties.addTask(String(ev.text || ""), day)
            else if (ev.cmd === "done") {
                // only what is still open is ticked: removing a file twice does not untick it
                const id = String(ev.id || "")
                const open = Duties.tasks.some(t => t.id === id && !t.done) || Duties.habits.some(h => h.id === id && !h.checks[day])
                if (open) Duties.toggle(id, day)
            }
            scheduleSync()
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

    function runCtl(line) {
        const parts = line.trim().split(/\s+/)
        if (parts.length === 0) return
        const cmd = parts[0].toLowerCase()
        const rest = line.trim().slice(parts[0].length).trim()
        if (cmd === "preset" && rest !== "") {
            const p = Settings.presetByName(rest)
            if (p) Settings.applyPreset(p)
        } else if (cmd === "workspace" && rest !== "") {
            const n = parseInt(rest, 10)
            if (n >= 1) KWin.switchTo(n)
        } else if (cmd === "notify" && rest !== "") {
            const bar = rest.indexOf("|")
            const title = bar >= 0 ? rest.slice(0, bar).trim() : "ZAIAC"
            const body = bar >= 0 ? rest.slice(bar + 1).trim() : rest
            Quickshell.execDetached(["notify-send", title, body])
        } else if (cmd === "lock") {
            ShellLock.lock()
        } else if (cmd === "panel" && parts.length >= 3) {
            const op = parts[1].toLowerCase(), name = parts[2]
            if (op === "open") Panels.setOpen(name, true)
            else if (op === "close") Panels.setOpen(name, false)
            else if (op === "toggle") Panels.toggle(name)
        }
    }

    function runWinCmd(id, cmd) {
        const w = winMap[id]
        const verb = cmd.trim().split(/\s+/)[0].toLowerCase()
        if (verb === "nox") { Nox.aboutWindow(); return }
        if (!w) return
        if (verb === "focus") Windows.activate(w)
        else if (verb === "minimize") Windows.minimize(w)
        else if (verb === "maximize" && typeof w === "object") w.maximized = true
        else if (verb === "close") Windows.closeWindow(w)
    }

    function runMediaCmd(cmd) {
        const c = cmd.trim().toLowerCase()
        if (c === "toggle") Media.toggle()
        else if (c === "play") { if (Media.active && !Media.playing) Media.toggle() }
        else if (c === "pause") { if (Media.active && Media.playing) Media.toggle() }
        else if (c === "next") Media.next()
        else if (c === "prev" || c === "previous") Media.previous()
    }

    function runAlertsCmd(cmd) {
        const s = cmd.trim()
        if (s.indexOf("notify ") === 0) runCtl(s)
        else if (s.indexOf("ack ") === 0) Alerts.acknowledge(s.slice(4).trim())
        else if (s === "clear") Notifs.clearAll()
    }

    function runSonarCmd(cmd) {
        const parts = cmd.trim().split(/\s+/)
        if (parts.length >= 2 && parts[0] === "stage") {
            const ip = parts[1]
            const h = (Sonar.hosts || []).find(x => x.ip === ip)
            Sonar.stage(ip, h ? Sonar.label(h) : ip, Sonar.isBlocked(ip))
        } else if (parts[0] === "open") {
            Panels.setOpen("net", true)
        }
    }

    function runNoxCmd(kind, text) {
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
        else if (action === "clip:set") Quickshell.execDetached(["sh", "-c", 'printf %s "$1" | wl-copy', "sh", target])
        else if (action === "alerts:notify") runCtl("notify " + target)
    }
}
