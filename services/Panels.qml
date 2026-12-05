// Panels.qml — open/closed state and geometry of the floating panels (modules/panels),
// remembered across reloads in ~/.local/state/quickshell/by-shell/<id>/panels.json.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property var list: [
        { key: "windows", label: "TASKS", alias: "tasks", desc: "recent windows with keyboard switching" },
        // label = the panel's own name (window title, PANELS menu, launcher ":name");
        // alias = the plain word that also works in the launcher and IPC
        { key: "media", label: "TAPEDECK",  alias: "media",     desc: "media center: cover, seek, players, output", hosted: true },
        { key: "web",   label: "DRAGNET",   alias: "browser",   desc: "light web browser (separate process)", external: true, app: "dragnet" },
        { key: "zoe",   label: "GLOAM",  alias: "gallery",   desc: "media gallery: video, music, images, links", external: true, app: "gloam" },
        { key: "timer", label: "HOURGLASS", alias: "timer",     desc: "stopwatch, countdowns, pomodoro" },
        { key: "notes", label: "SCRIBE",    alias: "notes",     desc: "markdown scratchpad", hosted: true },
        { key: "beat",  label: "GRINDER",   alias: "grinder",   desc: "beat machine and song sketcher: sections, step grid, live loop" },
        { key: "strata", label: "STRATA",   alias: "journal",   desc: "the day journal: the hours you worked, what played, your own words for the day", hosted: true },
        { key: "locket", label: "LOCKET",   alias: "passwords", desc: "passwords from your keyring, copied and gone again; your SSH and GPG keys" },
        { key: "nox",   label: "NOX",       alias: "agent",     desc: "the local agent: its tasks, the files it touches and the flow of its work" },
        { key: "net",   label: "SONAR",     alias: "netmon",    desc: "who your programs talk to, what can be reached, the firewall, live traffic" },
        { key: "dl",    label: "SIPHON",    alias: "downloads", desc: "yt-dlp / aria2 / curl queue" },
        { key: "sched", label: "ALMANAC",   alias: "sched",     desc: "systemd timers and cron", hosted: true },
        { key: "commands", label: "COMMANDS", alias: "commands", desc: "create, order and remove custom CONTROL blocks" },
        { key: "cfg",   label: "SETTINGS",  alias: "settings",  desc: "system settings, appearance, tuner and plugins" }
    ]
    // accepts the key, the alias or the name ("media", "tapedeck", "TAPEDECK")
    function resolve(name) {
        const n = String(name).toLowerCase()
        if (n === "tuner") return "cfg"
        const p = list.find(x => x.key === n || x.alias === n || x.label.toLowerCase() === n)
        return p ? p.key : n
    }
    function label(key) {
        if (Theme.aeroBar) {
            const labels = { cfg: "Control Panel", windows: "Tasks", media: "Media Player", notes: "Notes", timer: "Timer", net: "Network Monitor", dl: "Downloads", sched: "Task Scheduler", commands: "Custom Actions" }
            if (labels[key]) return labels[key]
        }
        const p = list.find(x => x.key === key); return p ? p.label : key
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
    // with REVISH_APP=<key>. A crash there leaves the shell alone, and closing it gives all of its memory back. In that
    // process `hostKey` is its one panel: open from the start, and closing it ends the process; any other panel it asks
    // for is the shell's to open.
    readonly property string hostKey: Quickshell.env("REVISH_APP") || ""
    readonly property var hostedKeys: hostKey !== "" ? [] : list.filter(p => p.hosted && !Debug.off("hosted")).map(p => p.key)
    function hosted(key) { return hostedKeys.indexOf(key) >= 0 }
    signal hostClose(string key)
    function isOpen(key) { key = resolve(key); return hostKey !== "" ? key === hostKey : !!open[key] }
    function entry(key) { return list.find(x => x.key === key) }
    // external panels (DRAGNET, GLOAM) are their own processes, driven over their sockets
    function external(key, flag) {
        const p = entry(key)
        if (!p || !p.external) return false
        run(key, flag)
        return true
    }
    // an app's command line: ReviSH's own programs, bin/revish-NAME, through scripts/app.sh (which builds one whose source
    // is newer in a checkout)
    function command(key, args) {
        return ["sh", Quickshell.shellPath("scripts/app.sh"), entry(resolve(key)).app].concat(args || [])
    }
    function run(key, args) { Quickshell.execDetached(command(key, args)) }
    function setOpen(key, v) {
        key = resolve(key)
        if (external(key, [v ? "--show" : "--hide"])) return
        if (hostKey !== "") {
            if (key === hostKey) { if (!v) Qt.quit() }
            else Quickshell.execDetached(["qs", "-p", Quickshell.shellDir, "ipc", "call", "panel", v ? "open" : "close", key])
            return
        }
        if (!v && hosted(key) && open[key]) hostClose(key)          // asked to finish first: it saves what it holds
        if (v) activated(key)
        if (!!open[key] === !!v) return
        const o = Object.assign({}, open)
        o[key] = !!v
        open = o
        saveTimer.restart()
    }
    // the browser (DRAGNET, bin/revish-dragnet) and the gallery (GLOAM, bin/revish-gloam) are their own processes: toggled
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

    // one process per hosted panel that is open; when it ends by itself (its own close button, a crash) the panel is closed
    Instantiator {
        model: root.hostedKeys
        delegate: Process {
            id: host
            required property string modelData
            readonly property bool wanted: root.loaded && !!root.open[modelData]
            command: ["qs", "-p", Quickshell.shellPath("app.qml")]
            // one arena, freed pages given back at once: 300 -> 125 MB for SCRIBE (see scripts/session-common.sh)
            environment: ({ REVISH_APP: modelData, REVISH_LOOK: HostLook.path, REVISH_SHELL_PID: String(Quickshell.processId), MALLOC_CONF: "narenas:1,dirty_decay_ms:0,muzzy_decay_ms:0" })
            function start() { HostLook.writeNow(); running = true }      // it starts in the shell's look (services/HostLook.qml)
            onWantedChanged: if (wanted) start(); else if (running) stopLate.restart()
            Component.onCompleted: if (wanted) start()
            onExited: {
                stopLate.stop()
                if (root.open[modelData]) root.setOpen(modelData, false)
            }
            property Connections ask: Connections {
                target: root
                function onHostClose(key) {
                    if (key === host.modelData && host.running && host.processId)
                        Quickshell.execDetached(["qs", "ipc", "--pid", String(host.processId), "call", "app", "close"])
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
                if (o.open && root.hostKey === "") root.open = o.open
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
