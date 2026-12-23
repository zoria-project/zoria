// Panels.qml — open/closed state and geometry of the floating panels (modules/panels),
// remembered across reloads in ~/.local/state/quickshell/by-shell/<id>/panels.json.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property var all: [
        { key: "windows", glyph: 0xF05AF, hint: "open windows", label: "TASKS", alias: "tasks", desc: "recent windows with keyboard switching" },
        // label = the panel's own name (window title, PANELS menu, launcher ":name");
        // glyph = its picture in every list of panels (a codepoint of the symbols font); hint = what it is, in two words
        // alias = the plain word that also works in the launcher and IPC
        { key: "media", glyph: 0xF075A, hint: "music and players", label: "TAPEDECK",  alias: "media",     desc: "media center: cover, seek, players, output", hosted: true },
        { key: "web", glyph: 0xF059F, hint: "web browser",   label: "TRAWL",     alias: "browser",   desc: "light web browser (separate process)", external: true, app: "dragnet" },
        { key: "timer", glyph: 0xF051F, hint: "timers", label: "HOURGLASS", alias: "timer",     desc: "stopwatch, countdowns, pomodoro", hosted: true },
        { key: "notes", glyph: 0xF03EB, hint: "notes", label: "SCRIBE",    alias: "notes",     desc: "markdown scratchpad", hosted: true },
        { key: "strata", glyph: 0xF0328, hint: "day journal", label: "STRATA",   alias: "journal",   desc: "the day journal: the hours you worked, what played, your own words for the day (separate process)", external: true, app: "strata" },
        { key: "locket", glyph: 0xF0306, hint: "passwords and keys", label: "LOCKET",   alias: "passwords", desc: "password manager: vault, one-time codes, keys, locked files (separate process)", external: true, app: "locket" },
        { key: "raven", glyph: 0xF15C6, hint: "send files", label: "RAVEN",     alias: "send",      desc: "files to and from your other computers on this network", hosted: true },
        { key: "nox", glyph: 0xF06A9, hint: "local agent",   label: "NOX",       alias: "agent",     desc: "the local agent: its tasks, the files it touches and the flow of its work (separate process)", external: true, app: "nox" },
        { key: "net", glyph: 0xF0437, hint: "network",   label: "FATHOM",    alias: "netmon",    desc: "who your programs talk to, what can be reached, the firewall, live traffic", hosted: true },
        { key: "dl", glyph: 0xF01DA, hint: "downloads",    label: "SIPHON",    alias: "downloads", desc: "recordings, whole or a part, files and torrents (separate process)", external: true, app: "siphon" },
        { key: "scrim", glyph: 0xF0E09, hint: "wallpapers", label: "SCRIM",     alias: "wallpapers", desc: "wallpapers, still and living: your folders, scenes, pictures from the net when you ask (separate process)", external: true, app: "scrim" },
        { key: "sched", glyph: 0xF00F0, hint: "schedules", label: "ALMANAC",   alias: "sched",     desc: "systemd timers and cron", hosted: true },
        { key: "commands", glyph: 0xF018D, hint: "control blocks", label: "COMMANDS", alias: "commands", desc: "create, order and remove custom CONTROL blocks" },
        { key: "wires", glyph: 0xF1398, hint: "when this, do that", label: "PATCHBAY", alias: "patchbay", desc: "cables from what happens to what is done: a build ends, a notice shows" },
        { key: "cfg", glyph: 0xF0493, hint: "settings",   label: "SETTINGS",  alias: "settings",  desc: "system settings, appearance, tuner and plugins", hosted: true }
    ]
    // What the menus show (bar → PANELS, the launcher's ":", the shortcut list): your order, without the ones switched off
    // (Settings → Apps → Panels; Config.panelsOrder, Config.panelsOff). SETTINGS cannot be switched off: it is the way back.
    readonly property var ordered: {
        const order = Config.panelsOrder || []
        const rank = k => { const i = order.indexOf(k); return i < 0 ? 1000 + all.findIndex(p => p.key === k) : i }
        return all.slice().sort((a, b) => rank(a.key) - rank(b.key))
    }
    function off(key) { return key !== "cfg" && (Config.panelsOff || []).indexOf(key) >= 0 }
    readonly property var list: ordered.filter(p => !off(p.key))
    function setOff(key, isOff) {
        if (key === "cfg") return
        const cur = (Config.panelsOff || []).filter(k => k !== key)
        if (isOff) { cur.push(key); if (isOpen(key)) setOpen(key, false); hostQuit(key) }
        Settings.set(Settings.schema.find(i => i.key === "panelsOff"), cur)
    }
    function move(key, delta) {
        const keys = ordered.map(p => p.key)
        const from = keys.indexOf(key), to = Math.max(0, Math.min(keys.length - 1, from + delta))
        if (from < 0 || from === to) return
        keys.splice(to, 0, keys.splice(from, 1)[0])
        Settings.set(Settings.schema.find(i => i.key === "panelsOrder"), keys)
    }
    function tray(key) { return (Config.panelsTray || []).indexOf(key) >= 0 }
    function setTray(key, on) {
        const cur = (Config.panelsTray || []).filter(k => k !== key)
        if (on) cur.push(key); else if (!isOpen(key)) hostQuit(key)
        Settings.set(Settings.schema.find(i => i.key === "panelsTray"), cur)
    }

    // accepts the key, the alias or the name ("media", "tapedeck", "TAPEDECK")
    function resolve(name) {
        const n = String(name).toLowerCase()
        if (n === "tuner") return "cfg"
        if (n === "sonar") return "net"           // the names until 2026-12-17, still understood
        if (n === "dragnet") return "web"
        const p = all.find(x => x.key === n || x.alias === n || x.label.toLowerCase() === n)
        return p ? p.key : n
    }
    function label(key) {
        if (Theme.aeroBar) {
            const labels = { cfg: "Settings", windows: "Tasks", media: "Media Player", notes: "Notes", timer: "Timer", net: "Network Monitor", dl: "Downloads", sched: "Task Scheduler", commands: "Custom Actions" }
            if (labels[key]) return labels[key]
        }
        const p = all.find(x => x.key === key); return p ? p.label : key
    }

    property var open: ({})
    property var minimized: ({})
    signal activated(string key)
    signal minimizeRequested(string key)
    function minimize(key) { key = resolve(key); if (isOpen(key)) minimizeRequested(key) }
    function setMinimized(key, value) {
        const next = Object.assign({}, minimized)
        next[key] = value
        minimized = next
    }
    property var geom: ({})          // key -> { x, y, w, h, positioned } (global compositor coordinates)
    property bool loaded: false

    // Hosted panels (ROADMAP 22): an application of its own process, the same QML run by a second Quickshell from app.qml
    // with ZORIA_APP=<key>. A crash there leaves the shell alone, and closing it gives all of its memory back. In that
    // process `hostKey` is its one panel: open from the start, and closing it ends the process; any other panel it asks
    // for is the shell's to open.
    readonly property string hostKey: Quickshell.env("ZORIA_APP") || ""
    readonly property var hostedKeys: hostKey !== "" ? [] : all.filter(p => p.hosted && !Debug.off("hosted")).map(p => p.key)
    function hosted(key) { return hostedKeys.indexOf(key) >= 0 }
    // A hosted panel in the "tray" (Config.panelsTray) is hidden when closed, not ended: it opens again at once, and
    // goes on holding its memory. `background` says which are running unseen; hostQuit ends one for good.
    property var background: ({})
    property bool hostHidden: false                   // in the application: its window is put away
    readonly property bool hostTray: Quickshell.env("ZORIA_APP_TRAY") === "1"
    signal hostQuit(string key)
    // what an application starts with (Settings: the page to open on, ZORIA_APP_ARG), and a call to a running one
    property var hostArgs: ({})
    function setHostArg(key, v) { const a = Object.assign({}, hostArgs); a[key] = String(v); hostArgs = a }
    signal hostCall(string key, string fn, string arg)
    // HOURGLASS, SONAR and RAVEN hold live work the shell does for them (the countdowns, the
    // readings, the engine): their applications show the shell's state and send their clicks here (IPC "hosted" in
    // shell.qml; services/HostedMirror.qml). Each service says which of its actions it takes.
    function fromApp(key, fn, text) {
        if (hostKey !== "") return false
        const svc = key === "timer" ? Timers : key === "net" ? Sonar : key === "raven" ? Raven : null
        if (!svc) return false
        let args
        try { args = JSON.parse(decodeURIComponent(text)) } catch (e) { return false }
        return svc.fromApp(String(fn), Array.isArray(args) ? args : [])
    }
    function setBackground(key, v) { if (!!background[key] === !!v) return; const b = Object.assign({}, background); if (v) b[key] = true; else delete b[key]; background = b }
    function isOpen(key) { key = resolve(key); return hostKey !== "" ? key === hostKey && !hostHidden : !!open[key] }
    function entry(key) { return all.find(x => x.key === key) }
    // external panels (DRAGNET, LOCKET, NOX, SCRIM, SIPHON, STRATA) are their own processes, driven over their sockets or the session bus
    function external(key, flag) {
        const p = entry(key)
        if (!p || !p.external) return false
        run(key, flag)
        return true
    }
    // an app's command line: ZORIA's own programs, bin/zoria-NAME, through scripts/app.sh (which builds one whose source
    // is newer in a checkout)
    function command(key, args) {
        return ["sh", Quickshell.shellPath("scripts/app.sh"), entry(resolve(key)).app].concat(args || [])
    }
    function run(key, args) { Quickshell.execDetached(command(key, args)) }
    function setOpen(key, v) {
        key = resolve(key)
        if (external(key, [v ? "--show" : "--hide"])) return
        if (hostKey !== "") {
            const tell = () => Quickshell.execDetached(["qs", "-p", Quickshell.shellDir, "ipc", "call", "panel", v ? "open" : "close", key])
            if (key !== hostKey) tell()
            else if (v) hostHidden = false
            else if (hostTray) { if (!hostHidden) { hostHidden = true; tell() } }       // its own close button: the shell hears of it
            else Qt.quit()
            return
        }
        if (v && off(key)) return
        if (v) activated(key)
        if (!!open[key] === !!v) return
        const o = Object.assign({}, open)
        o[key] = !!v
        open = o
        saveTimer.restart()
    }
    // What every launcher does with a panel you pick (ROADMAP 67): open it, or bring it forward when it is open already
    // (also back from minimised). Never closes: picking a thing by name is asking for it.
    function bring(key) { setOpen(key, true) }
    // the browser (DRAGNET, bin/zoria-dragnet) is a process of its own: toggled
    // over their sockets
    function toggle(key) {
        key = resolve(key)
        if (external(key, ["--toggle"])) return
        setOpen(key, minimized[key] || !open[key])
    }
    function setGeometry(key, r) {
        const g = Object.assign({}, geom)
        const old = g[key] || ({})
        g[key] = { x: Math.round(r.x), y: Math.round(r.y), w: Math.round(r.w), h: Math.round(r.h),
            positioned: r.positioned !== undefined ? !!r.positioned : old.positioned === true }
        geom = g
        saveTimer.restart()
    }

    // one process per hosted panel that is open (or waits in the tray); when it ends by itself (a crash) the panel is closed
    Instantiator {
        model: root.hostedKeys
        delegate: Process {
            id: host
            required property string modelData
            readonly property bool wanted: root.loaded && !!root.open[modelData]
            readonly property bool tray: root.tray(modelData)
            command: ["qs", "-p", Quickshell.shellPath("app.qml")]
            // one arena, freed pages given back at once: 300 -> 125 MB for SCRIBE (see scripts/session-common.sh)
            environment: ({ ZORIA_APP: modelData, ZORIA_LOOK: HostLook.path, ZORIA_SHELL_PID: String(Quickshell.processId),
                            ZORIA_STATE: Quickshell.statePath("panels.json").replace(/\/panels\.json$/, ""), ZORIA_APP_ARG: root.hostArgs[modelData] || "",
                            ZORIA_APP_TRAY: tray ? "1" : "0", MALLOC_CONF: "narenas:1,dirty_decay_ms:0,muzzy_decay_ms:0" })
            property bool ending: false          // it was asked to finish and has not gone yet
            function start() { ending = false; HostLook.writeNow(); running = true }      // it starts in the shell's look (services/HostLook.qml)
            function tell(what) { if (running && processId) Quickshell.execDetached(["qs", "ipc", "--pid", String(processId), "call", "app", what]) }
            function end() { ending = true; tell("close"); stopLate.restart() }           // asked to finish first: it saves what it holds
            onWantedChanged: {
                if (wanted) { if (ending && running) return; stopLate.stop(); if (running) tell("reveal"); else start() }      // on its way out: a new one follows it
                else if (running) { if (tray) tell("hide"); else end() }
                root.setBackground(modelData, running && !wanted)
            }
            Component.onCompleted: if (wanted) start()
            onRunningChanged: root.setBackground(modelData, running && !wanted)
            onExited: {
                stopLate.stop()
                if (ending && wanted) { ending = false; Qt.callLater(() => { if (wanted && !running) start() }); return }      // opened again meanwhile
                ending = false
                if (root.open[modelData]) root.setOpen(modelData, false)
            }
            property Connections ask: Connections {
                target: root
                function onHostQuit(key) { if (key === host.modelData && host.running) host.end() }
                function onHostCall(key, fn, arg) {
                    if (key === host.modelData && host.running && host.processId)
                        Quickshell.execDetached(["qs", "ipc", "--pid", String(host.processId), "call", "app", fn, arg])
                }
            }
            property Timer stopLate: Timer { interval: 3000; onTriggered: host.running = false }      // it did not go by itself
        }
    }

    FileView {
        id: file
        path: Quickshell.statePath("panels.json")
        printErrors: false
        onLoaded: {
            try {
                const o = JSON.parse(file.text())
                if (o.open && root.hostKey === "") {
                    for (const p of root.all) if (p.external) delete o.open[p.key]      // open when it became a program of its own
                    root.open = o.open
                }
                if (o.geom) root.geom = o.geom
            } catch (e) {}
            root.loaded = true
        }
        onLoadFailed: root.loaded = true
    }
    Timer {
        id: saveTimer
        interval: 400
        onTriggered: file.setText(JSON.stringify({ open: root.open, geom: root.geom }, null, 2) + "\n")
    }
}
