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
        { key: "media", label: "TAPEDECK",  alias: "media",     desc: "media center: cover, seek, players, output" },
        { key: "web",   label: "DRAGNET",   alias: "browser",   desc: "light web browser (separate process)", external: true, app: "dragnet" },
        { key: "zoe",   label: "GLOAM",  alias: "gallery",   desc: "media gallery: video, music, images, links", external: true, app: "gloam" },
        { key: "timer", label: "HOURGLASS", alias: "timer",     desc: "stopwatch, countdowns, pomodoro" },
        { key: "notes", label: "SCRIBE",    alias: "notes",     desc: "markdown scratchpad" },
        { key: "beat",  label: "GRINDER",   alias: "grinder",   desc: "beat machine and song sketcher: sections, step grid, live loop" },
        { key: "strata", label: "STRATA",   alias: "journal",   desc: "the day journal: the hours you worked, what played, your own words for the day" },
        { key: "locket", label: "LOCKET",   alias: "passwords", desc: "passwords from your keyring, copied and gone again; your SSH and GPG keys" },
        { key: "nox",   label: "NOX",       alias: "agent",     desc: "the local agent: its tasks, the files it touches and the flow of its work" },
        { key: "net",   label: "SONAR",     alias: "netmon",    desc: "who your programs talk to, what can be reached, the firewall, live traffic" },
        { key: "dl",    label: "SIPHON",    alias: "downloads", desc: "yt-dlp / aria2 / curl queue" },
        { key: "sched", label: "ALMANAC",   alias: "sched",     desc: "systemd timers and cron" },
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

    function isOpen(key) { return !!open[resolve(key)] }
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

    FileView {
        id: file
        path: Quickshell.statePath("panels.json")
        printErrors: false
        onLoaded: {
            try {
                const o = JSON.parse(file.text())
                if (o.open) root.open = o.open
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
