// Settings.qml — everything the TUNER panel can change, and where it is kept.
//
// Config.qml and Theme.qml stay the defaults. Whatever you change here is written to
// settings.json in the shell's state directory and applied on top at startup, so an
// update of the shell files never wipes your tweaks and RESET always has something to go back to.
//
// The INPUT group is different: those are KDE's own user-level settings (kcminputrc, kxkbrc,
// kdeglobals through scripts/kde-input.sh). They are read from and written to KDE, not here —
// nothing in this shell ever touches anything that needs a password.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config
import "settingsFile.js" as SettingsFile
import "PresetMemory.js" as PresetMemory

Singleton {
    id: root

    readonly property var gestureActions: ["off", "overview", "desktop", "grid", "launcher", "control", "tasklist", "clipboard", "media"]
    property string settingsError: ""
    property var values: ({})          // "config.barHeight" -> value
    property var defaults: ({})        // captured before anything is applied
    property bool loaded: false
    property bool captured: false
    property string requestedDomain: Panels.hostKey === "cfg" && (Quickshell.env("ZORIA_APP_ARG") || "") !== "" ? Quickshell.env("ZORIA_APP_ARG") : "PRESETS"
    property string shownPage: ""          // the page the settings window shows (IPC: panel page; tests)
    signal domainRequested(string domain)
    function openDomain(domain) {
        requestedDomain = domain
        if (Panels.hosted("cfg")) {        // the window is the Settings application: it opens on that page, or turns to it
            Panels.setHostArg("cfg", domain)
            Panels.setOpen("cfg", true)
            Panels.hostCall("cfg", "page", domain)
            return
        }
        SystemSettings.refresh()
        Panels.setOpen("cfg", true)
        domainRequested(domain)
    }
    // "Arrange on desktop": the window goes, the desktop's edit mode opens (modules/desktop/DesktopEditor.qml)
    function arrangeDesktop() {
        if (remote) { tellShell(["desk", "edit"]); Panels.setOpen("cfg", false); return }
        Panels.setOpen("cfg", false)
        DeskWidgets.enter("")
    }
    // the application tells the shell which page it shows (app.qml), for `panel page`
    onShownPageChanged: if (Panels.hostKey === "cfg") tellShell(["panel", "shown", shownPage])

    // ================================================================ Settings as an application (ROADMAP Open work 7.3)
    // The settings window runs as a process of its own (app.qml, ZORIA_APP=cfg). It holds the same Settings, but writes
    // nothing: every change goes to the shell, which sets it, writes settings.json and does what a setting does beyond
    // itself (helpers, a preset's reload) once. The window shows a change at once and follows settings.json, which both
    // processes watch, so a change made anywhere else (the desktop's edit mode, the file by hand) shows in the other.
    // every application of its own process (SCRIBE, RAVEN, SONAR, ...) sends its changes the same way: the shell is the one writer
    readonly property bool remote: Panels.hostKey !== ""
    readonly property string stateDir: Quickshell.env("ZORIA_STATE") || ""
    function statePathOf(name) { return stateDir !== "" ? stateDir + "/" + name : Quickshell.statePath(name) }
    function tellShell(args) { Quickshell.execDetached(["qs", "-p", Quickshell.shellDir, "ipc", "call"].concat(args)) }
    // a schema item travels as its id; `qs ipc` splits an argument at a comma, so the JSON goes URI-encoded
    function pack(v) {
        if (v === null || typeof v !== "object") return v
        if (schema.indexOf(v) >= 0) return { "__item": id(v) }
        if (Array.isArray(v)) return v.map(pack)
        if (v.r !== undefined && v.g !== undefined && v.b !== undefined && v.a !== undefined) return String(v)
        const o = {}
        for (const k in v) if (typeof v[k] !== "function") o[k] = pack(v[k])
        return o
    }
    function unpack(v) {
        if (v === null || typeof v !== "object") return v
        if (Array.isArray(v)) return v.map(unpack)
        if (typeof v.__item === "string") return schema.find(i => id(i) === v.__item) || null
        const o = {}
        for (const k in v) o[k] = unpack(v[k])
        return o
    }
    function encodeArg(v) { return encodeURIComponent(JSON.stringify(pack(v))) }
    function decodeArg(s) { return unpack(JSON.parse(decodeURIComponent(s))) }
    // changes made in a burst (a slider's drag) go as one message
    property var outbox: ({})
    function send(item, value) {
        const o = Object.assign({}, outbox)
        o[id(item)] = value === undefined ? { "__reset": true } : pack(value)
        outbox = o
        quietUntil = Date.now() + 600
        outboxTimer.restart()
    }
    function flush() {
        outboxTimer.stop()
        if (!Object.keys(outbox).length) return
        tellShell(["settings", "apply", encodeURIComponent(JSON.stringify(outbox))])
        outbox = ({})
    }
    Timer { id: outboxTimer; interval: 80; onTriggered: root.flush() }
    // one of the actions below, done by the shell; true when it went there
    readonly property var remoteActions: ["applyPreset", "revertPreset", "saveCustomPreset", "deleteCustomPreset", "applySlot", "resetOverride",
        "resetAllOverrides", "restoreGroup", "importChanges", "resetAll", "importPalette", "applyAppearance", "applyPresetValues"]
    function forward(name, args) {
        if (!remote) return false
        flush()
        tellShell(["settings", "invoke", name, encodeArg(Array.from(args))])
        return true
    }
    // in the shell: what the application sends (shell.qml, IPC "settings")
    function applyFromApp(text) {
        const o = JSON.parse(decodeURIComponent(text))
        bulk = Object.keys(o).length > 1
        try {
            for (const k in o) {
                const item = schema.find(i => id(i) === k)
                if (!item) continue
                if (o[k] && typeof o[k] === "object" && o[k].__reset === true) reset(item)
                else set(item, unpack(o[k]))
            }
        } finally { bulk = false }
    }
    function callFromApp(name, text) {
        if (remoteActions.indexOf(name) < 0 || typeof root[name] !== "function") return false
        root[name].apply(root, decodeArg(text))
        return true
    }
    // settings.json changed outside this process: take what differs (the other process wrote it, or a hand did)
    property var written: []               // what this process wrote last: its own writes coming back are not changes
    property real quietUntil: 0            // the application: while its own changes are on their way, the file lags behind
    Timer { id: lateMerge; interval: 700; onTriggered: file.reload() }
    function merge(text) {
        if (written.indexOf(text) >= 0) return
        if (remote && Date.now() < quietUntil) { lateMerge.restart(); return }
        const decoded = SettingsFile.decode(text)
        if (decoded.error) return
        const known = {}
        for (const item of schema) known[id(item)] = item
        const next = {}
        for (const k in decoded.values) if (known[k]) next[k] = decoded.values[k]
        const clean = withoutRetired(next)
        const changedItems = []
        for (const k in Object.assign({}, values, clean)) {
            if (JSON.stringify(values[k]) === JSON.stringify(clean[k])) continue
            const item = known[k]
            if (!item) continue
            changedItems.push(item)
            if (item.target === "system" || item.target === "kde") continue
            if (clean.hasOwnProperty(k)) object(item.target)[propName(item)] = runtimeValue(item, coerce(item, clean[k]))
            else if (defaults.hasOwnProperty(k)) object(item.target)[propName(item)] = defaults[k]
        }
        if (!changedItems.length) return
        values = clean
        inferPreset()
        refreshMonochrome()
        for (const item of changedItems) updateAppPresets(item)
    }

    // every module the bar can show, in the order the bar draws them
    readonly property var barModules: [
        { key: "launcher", label: "launcher button" },
        { key: "workspaces", label: "workspaces" },
        { key: "overview", label: "overview" },
        { key: "media", label: "now playing" },
        { key: "cpu", label: "CPU" },
        { key: "mem", label: "MEM" },
        { key: "gpu", label: "GPU" },
        { key: "temp", label: "TMP" },
        { key: "timer", label: "countdown" },
        { key: "downloads", label: "downloads" },
        { key: "awake", label: "no-sleep" },
        { key: "net", label: "network" },
        { key: "bt", label: "bluetooth" },
        { key: "vol", label: "volume" },
        { key: "mic", label: "mic muted" },
        { key: "bat", label: "battery" },
        { key: "kbd", label: "keyboard layout" },
        { key: "clip", label: "CLIP" },
        { key: "shot", label: "SHOT" },
        { key: "nite", label: "NITE" },
        { key: "game", label: "game mode" },
        { key: "tray", label: "system tray" },
        { key: "panels", label: "PANELS menu" },
        { key: "admin", label: "admin button" },
        { key: "control", label: "control button" },
        { key: "clock", label: "clock" },
        { key: "session", label: "session button (your name: lock, log out, shut down)" }
    ]
    readonly property var quickModules: [
        { key: "wifi", label: "Wi-Fi" },
        { key: "bluetooth", label: "Bluetooth" },
        { key: "night", label: "Night light" },
        { key: "dnd", label: "Do not disturb" },
        { key: "mute", label: "Speaker mute" },
        { key: "mic", label: "Microphone mute" },
        { key: "awake", label: "No sleep" },
        { key: "remind", label: "Reminder" },
        { key: "mail", label: "Mail" }
    ]

    // group, key, target, type, label, min, max, step, options
    readonly property var schema: baseSchema.map(item => {
        let it = withMeta(item)
        if (!Compositor.nativeSession) return it
        if (item.target === "kde" && item.key === "numlock" && Compositor.labwc)
            return Object.assign({}, it, { available: false })
        if (item.unavailableOn && Compositor.backend === item.unavailableOn)
            return Object.assign({}, it, { available: false, unavailableReason: "labwc hands touchpad gestures to the applications: it has none of its own" })
        if ((item.key === "dockPerDesktop" || item.key === "dockPinsPerWorkspace") && !Windows.knowsWorkspaces)
            return Object.assign({}, it, { available: false, unavailableReason: "This compositor does not say which workspace a window is on" })
        return it
    }).concat(SystemSettings.schema)

    // Registry fields of PRESETS 0.15: slot, appliesTo, requires, restart, risky, expert, introducedBy.
    // Items may set any of them; the rest come from the group. `requires` is a list of
    // "compositor:<name>", "font:<family>" or "cmd:<tool>" and is checked by unmet().
    readonly property var groupSlot: ({
        BAR: "structure", DOCK: "structure", CONTROL: "structure", WORKSPACES: "structure", BEHAVIOUR: "structure",
        COLORS: "palette", THEMES: "palette", WALLPAPER: "palette", TYPE: "type", AMBIENCE: "ambience",
        LOOK: "frame", INPUT: "system", CAPTURE: "system", PATHS: "system", LOCK: "system", PLUGINS: "system"
    })
    readonly property var riskyKeys: ["barPosition", "desktopLayout", "dockVisibility", "launcherStyle"]
    function withMeta(item) {
        const meta = {
            slot: groupSlot[item.group] || "structure",
            appliesTo: item.target === "kde" ? "toolkit" : item.group === "INPUT" ? "system" : "shell",
            requires: [], restart: "none", risky: riskyKeys.indexOf(item.key) >= 0,
            expert: false, introducedBy: ""
        }
        return Object.assign(meta, item)
    }
    // "" when usable; otherwise the reason to show next to the dimmed knob. The value is still stored (P10).
    function unmet(item) {
        if (item.available === false) return item.unavailableReason || "Not available in this session"
        for (const r of (item.requires || [])) {
            const i = r.indexOf(":"), kind = r.slice(0, i), what = r.slice(i + 1)
            if (kind === "compositor" && Compositor.backend !== what) return "Needs " + what
            if (kind === "font" && Qt.fontFamilies().indexOf(what) < 0) return "Needs the font " + what
            if (kind === "unless") {                    // "unless:barStyle=deskpanel": no effect while that other setting has this value
                const eq = what.indexOf("="), key = what.slice(0, eq), value = what.slice(eq + 1)
                const other = baseSchema.find(i => i.target === "config" && i.key === key)
                if (String(Config[key]) === value) return "No effect while “" + (other ? other.label : key) + "” is " + value
                continue
            }
            if (kind === "config" && !Config[what]) {
                const other = baseSchema.find(i => i.target === "config" && i.key === what)
                return "Needs “" + (other ? other.label : what) + "” on"
            }
        }
        return ""
    }
    readonly property var appPresets: ["Follow desktop"].concat(builtinPresets.map(p => p.name))
    readonly property var baseSchema: [
        { group: "PLUGINS", target: "config", key: "enabledPlugins", type: "list", label: "enabled plugins", editorOnly: true },
        { group: "RAVEN", target: "config", key: "ravenOn", type: "bool", label: "listen on this network (off: no port is open and no one sees this computer)", noPreset: true },
        { group: "RAVEN", target: "config", key: "ravenName", type: "string", label: "this computer's name to the others (empty: its host name)", noPreset: true },
        { group: "RAVEN", target: "config", key: "ravenDrive", type: "bool", label: "the drive: folders kept the same on your computers and your phone (Syncthing, your network only)", noPreset: true },
        { group: "RAVEN", target: "config", key: "ravenDir", type: "string", folder: true, label: "where received files go", noPreset: true },
        { group: "PANELS", target: "config", key: "panelsOff", type: "list", label: "panels switched off", editorOnly: true, noPreset: true },
        { group: "PANELS", target: "config", key: "panelsOrder", type: "list", label: "order of the panels", editorOnly: true, noPreset: true },
        { group: "PANELS", target: "config", key: "panelsTray", type: "list", label: "panels kept running when closed", editorOnly: true, noPreset: true },

        // ------------------------------------------------------------------ look & scaling
        { group: "LOOK", target: "config", key: "uiScale", type: "int", min: 75, max: 200, step: 5, label: "interface scale", noPreset: true },
        { group: "LOOK", target: "config", key: "frameScale", type: "int", min: 75, max: 200, step: 5, label: "window frame scale", noPreset: true },
        { group: "LOOK", target: "theme", key: "opacityBar", type: "real", min: 0.3, max: 1, step: 0.02, label: "bar opacity" },
        { group: "LOOK", target: "theme", key: "opacityDock", type: "real", min: 0.3, max: 1, step: 0.02, label: "dock opacity" },
        { group: "LOOK", target: "theme", key: "opacityPanel", type: "real", min: 0.3, max: 1, step: 0.02, label: "panel opacity" },
        { group: "LOOK", target: "theme", key: "opacityOverlay", type: "real", min: 0.3, max: 1, step: 0.02, label: "overlay opacity (control, launcher)" },
        { group: "LOOK", target: "theme", key: "scrim", type: "color", label: "scrim behind overlays (#AARRGGBB)" },
        { group: "LOOK", target: "theme", key: "radius", type: "int", min: 0, max: 20, label: "corner radius" },
        { group: "LOOK", target: "theme", key: "shadow", type: "int", min: 0, max: 14, label: "drop shadow (px)" },
        { group: "LOOK", target: "theme", key: "shadowColor", type: "color", label: "shadow colour (#AARRGGBB)" },
        { group: "LOOK", target: "theme", key: "brackets", type: "bool", label: "HUD corner marks" },
        { group: "LOOK", target: "theme", key: "bracket", type: "int", min: 0, max: 24, label: "corner mark length" },
        { group: "LOOK", target: "theme", key: "bracketThickness", type: "int", min: 1, max: 6, label: "corner mark thickness" },
        { group: "LOOK", target: "theme", key: "border", type: "int", min: 0, max: 4, label: "border width" },
        { group: "LOOK", target: "theme", key: "gap", type: "int", min: 0, max: 24, label: "gap" },
        { group: "LOOK", target: "theme", key: "pad", type: "int", min: 2, max: 28, label: "padding" },
        { group: "LOOK", target: "theme", key: "anim", type: "int", min: 0, max: 400, step: 10, label: "animation (ms)" },
        { group: "LOOK", target: "config", key: "iconStyle", type: "enum", label: "app icons",
          options: ["theme", "mono", "native", "gray"] },
        { group: "LOOK", target: "config", key: "presetIcons", type: "enum", noPreset: true,
          label: "app icons when a preset draws them in one colour (GHOST and its variants)",
          options: ["preset", "icons", "system"] },
        { group: "LOOK", target: "config", key: "meterStyle", type: "enum", label: "meters and sliders",
          options: ["ascii", "blocks", "nerd", "smooth", "hairline"] },
        { group: "LOOK", target: "config", key: "surfaceStyle", type: "enum", label: "surface construction",
          options: ["hud", "glass", "flat", "bevel", "slab"] },
        { group: "LOOK", target: "config", key: "motionStyle", type: "enum", label: "motion family",
          options: ["none", "snappy", "fluid", "mechanical", "ritual"] },
        { group: "LOOK", target: "config", key: "scannerStyle", type: "enum", label: "window scanner, window menu and FATHOM's map",
          options: ["hud", "inspector"], introducedBy: "SLAB WORKSPACE" },

        // ------------------------------------------------------------------ bar
        { group: "BAR", target: "config", key: "desktopLayout", type: "enum", label: "surface type",
          options: ["panel+dock", "panel", "bar"], requires: ["unless:barStyle=deskpanel"] },      // the desk panel is the whole arrangement
        { group: "BAR", target: "config", key: "barPosition", type: "enum", label: "panel edge", options: ["top", "bottom", "left", "right"],
          requires: ["unless:barStyle=deskpanel"] },          // the desk panel is always at the bottom (ROADMAP 81)
        { group: "BAR", target: "config", key: "barHeight", type: "int", min: 24, max: 80, label: "bar height" },
        { group: "BAR", target: "config", key: "barMargin", type: "int", min: 0, max: 32, label: "bar margin" },
        { group: "BAR", target: "config", key: "clockFormat", type: "string", label: "clock format (HH:mm)", choices: ["HH:mm", "HH:mm:ss", "h:mm AP"], example: "time" },
        { group: "BAR", target: "config", key: "clockDateFormat", type: "string", label: "date under the clock (ddd dd MMM)", choices: ["", "ddd dd MMM", "dddd d MMMM", "dd.MM.yyyy", "yyyy-MM-dd"], example: "time" },
        { group: "BAR", target: "config", key: "panelIconSize", type: "int", min: 18, max: 42, label: "integrated task icon size" },
        { group: "BAR", target: "config", key: "panelTaskLabels", type: "enum", options: ["icons", "icons + names", "names"], label: "task display" },
        { group: "BAR", target: "config", key: "barLabelStyle", type: "enum", label: "system module labels",
          options: ["text", "nerd", "icons"] },
        { group: "BAR", target: "config", key: "barIslands", type: "bool", label: "bar groups on rounded islands", introducedBy: "STANDARD" },
        { group: "BAR", target: "config", key: "barIslandTints", type: "map", label: "a colour for each island (group name: colour)", editorOnly: true, introducedBy: "REDLINE" },
        { group: "BAR", target: "config", key: "barStyle", type: "enum", label: "bar construction",
          options: ["hud", "taskbar", "plasma", "frontpanel", "deskpanel", "workbench", "attache"] },
        { group: "BAR", target: "config", key: "barAppName", type: "bool", label: "focused app name in the bar", introducedBy: "PORCELAIN" },
        { group: "BAR", target: "config", key: "barModules", type: "modules", label: "modules on the bar" },
        { group: "BAR", target: "config", key: "barOrder", type: "list", label: "order of the bar's groups", editorOnly: true, noPreset: true },
        { group: "BAR", target: "config", key: "userPanels", type: "list", label: "panels of your own", editorOnly: true, noPreset: true },
        { group: "BAR", target: "config", key: "barStatusOrder", type: "list", label: "order of the status island's chips", editorOnly: true, noPreset: true },      // 7.2
        { group: "BAR", target: "config", key: "barMiddle", type: "list", label: "blocks in the middle of the bar", editorOnly: true, noPreset: true },
        { group: "BAR", target: "config", key: "barSpan", type: "list", label: "how much of its edge the bar takes (from, to, in percent)", editorOnly: true, noPreset: true },
        { group: "BAR", target: "config", key: "barSideWidth", type: "int", min: 0, max: 320, label: "width on a side", editorOnly: true, noPreset: true },
        { group: "BAR", target: "config", key: "barVisibility", type: "enum", label: "when the bar is there", options: ["always", "autohide", "dodge"], editorOnly: true, noPreset: true },
        { group: "BAR", target: "config", key: "barOff", type: "bool", label: "no bar", editorOnly: true, noPreset: true },
        { group: "DOCK", target: "config", key: "dockBlocks", type: "list", label: "blocks in the dock after its applications", editorOnly: true, noPreset: true },

        // ------------------------------------------------------------------ dock & launcher
        { group: "DOCK", target: "config", key: "dockVisibility", type: "enum", label: "dock mode",
          options: ["always", "autohide", "dodge", "cover"] },
        { group: "DOCK", target: "config", key: "dockLayer", type: "enum", label: "dock layer", options: ["top", "bottom"] },
        { group: "DOCK", target: "config", key: "dockIconSize", type: "int", min: 20, max: 72, label: "dock icon size" },
        { group: "DOCK", target: "config", key: "dockHoverScale", type: "real", min: 1, max: 1.6, step: 0.05, label: "dock hover scale" },
        { group: "DOCK", target: "config", key: "dockBounce", type: "int", min: 0, max: 12, label: "dock bounce" },
        { group: "DOCK", target: "config", key: "dockHideDelay", type: "int", min: 200, max: 5000, step: 100, label: "dock hide delay (ms)" },
        { group: "DOCK", target: "config", key: "dockLabels", type: "bool", label: "app name under every icon" },
        { group: "DOCK", target: "config", key: "dockRunning", type: "bool", label: "show running apps too" },
        { group: "DOCK", target: "config", key: "dockMagnify", type: "bool", label: "dock magnification (a bell around the pointer)", introducedBy: "PORCELAIN" },
        { group: "DOCK", target: "config", key: "dockTiles", type: "bool", label: "utility tiles in the vertical dock", introducedBy: "SLAB WORKSPACE" },
        { group: "DOCK", target: "config", key: "dockStyle", type: "enum", label: "dock construction",
          options: ["floating", "shelf", "taskstrip", "nextstep", "none"] },
        { group: "DOCK", target: "config", key: "dockPerDesktop", type: "bool", label: "this desktop only" },
        { group: "DOCK", target: "config", key: "dockPinsPerWorkspace", type: "bool", label: "pinned applications per workspace", noPreset: true,
          requires: ["config:dockPerDesktop"] },
        { group: "DOCK", target: "config", key: "dockWorkspacePins", type: "map", label: "pinned applications of each workspace", editorOnly: true, noPreset: true },
        { group: "DOCK", target: "config", key: "dockPins", type: "list", label: "dock pins (desktop ids)", editorOnly: true, noPreset: true },      // picked by icon (modules/settings/PinsPicker.qml)
        { group: "DOCK", target: "config", key: "launcherWidth", type: "int", min: 420, max: 1400, step: 10, label: "launcher width" },
        { group: "DOCK", target: "config", key: "launcherHeight", type: "int", min: 300, max: 1200, step: 10, label: "launcher height" },
        { group: "DOCK", target: "config", key: "launcherWideWidth", type: "int", min: 500, max: 1600, step: 10, label: "palette width" },
        { group: "DOCK", target: "config", key: "launcherWideHeight", type: "int", min: 300, max: 1200, step: 10, label: "palette height" },
        { group: "DOCK", target: "config", key: "launcherResults", type: "int", min: 10, max: 500, step: 10, label: "RUN results kept" },
        { group: "DOCK", target: "config", key: "launcherStyle", type: "enum", label: "launcher style",
          options: ["palette", "menu", "grid", "two-pane", "columns", "cascade", "looking-glass", "descent", "deck", "attache"] },
        { group: "DOCK", target: "config", key: "launcherAnchored", type: "bool", label: "the palette at the panel's corner" },
        { group: "DOCK", target: "config", key: "launcherDeckTiles", type: "bool", label: "the deck's results as tiles" },
        { group: "DOCK", target: "config", key: "launcherAppsTab", type: "bool", label: "Apps tab in the palette launcher", introducedBy: "PORCELAIN" },
        { group: "DOCK", target: "config", key: "launcherScan", type: "bool", label: "identification card in the palette launcher", introducedBy: "GHOST" },
        { group: "DOCK", target: "config", key: "launcherScanShows", type: "enum", label: "picture on the identification card", noPreset: true,
          options: ["icon", "portrait", "portrait-first"] },
        { group: "DOCK", target: "config", key: "launcherGridColumns", type: "int", min: 0, max: 16, label: "app grid columns (0 = fit)", introducedBy: "BLACKOUT" },
        { group: "DOCK", target: "config", key: "launcherIconSize", type: "int", min: 0, max: 128, step: 4, label: "app grid icon size (0 = auto)", introducedBy: "BLACKOUT" },
        { group: "DOCK", target: "config", key: "launcherCorner", type: "enum", label: "launcher corner (center: the middle of the screen)",
          options: ["left", "right", "center"] },

        // ------------------------------------------------------------------ themes
        { group: "THEMES", target: "config", key: "qtPreset", type: "enum", options: root.appPresets, label: "Qt and KDE preset", noPreset: true, nativeOnly: true },
        { group: "THEMES", target: "config", key: "gtkPreset", type: "enum", options: root.appPresets, label: "GTK 3 and 4 preset", noPreset: true, nativeOnly: true },
        { group: "THEMES", target: "config", key: "themeToKde", type: "bool", label: "also restyle KDE apps", kdeOnly: true },
        { group: "THEMES", target: "config", key: "terminalPalette", type: "enum", label: "Terminal palette", options: ["shell", "auto", "bsd", "rio", "midnight", "aurora", "neon", "polar", "terminal"] },
        { group: "THEMES", target: "config", key: "themeToTerminal", type: "bool", label: "also restyle alacritty" },
        { group: "THEMES", target: "config", key: "themeToZed", type: "bool", label: "also restyle Zed (in this session only)", noPreset: true },
        { group: "THEMES", target: "config", key: "themeToShell", type: "bool", label: "also restyle fish" },
        // The id a preset gives its console palette when "Terminal palette" is auto. (It used to pick a fastfetch layout
        // too; fastfetch is no longer themed: your own fastfetch config is yours.)
        { group: "THEMES", target: "config", key: "fastfetchProfile", type: "string", label: "console palette of the preset", editorOnly: true },
        { group: "THEMES", target: "config", key: "presetFetch", type: "bool", label: "the preset's fetch in fish (off: your own fastfetch config, or the hare)", noPreset: true },

        // ------------------------------------------------------------------ workspaces
        { group: "WORKSPACES", target: "kde", key: "desktops", type: "int", min: 1, max: 12, label: "virtual desktops" },
        { group: "WORKSPACES", target: "config", key: "workspaceColumns", type: "int", min: 0, max: 12, label: "columns per group (0 = automatic)" },
        { group: "WORKSPACES", target: "config", key: "workspaceGroupSize", type: "int", min: 0, max: 12, label: "desktops per group (0 = one group)" },
        { group: "WORKSPACES", target: "config", key: "workspaceGroupNames", type: "string", label: "group names, separated by commas" },
        { group: "WORKSPACES", target: "config", key: "workspaceCellSize", type: "int", min: 0, max: 48, label: "cell size (0 = automatic)" },
        { group: "WORKSPACES", target: "config", key: "workspaceRadius", type: "int", min: 0, max: 24, label: "frame corner radius" },
        { group: "WORKSPACES", target: "config", key: "workspaceBorder", type: "int", min: 0, max: 4, label: "frame thickness" },
        { group: "WORKSPACES", target: "config", key: "workspaceGap", type: "int", min: 0, max: 12, label: "spacing" },
        { group: "WORKSPACES", target: "config", key: "workspacePills", type: "bool", label: "round marks, the current one a wide pill", introducedBy: "STANDARD" },
        { group: "WORKSPACES", target: "config", key: "workspaceHeart", type: "bool", label: "a heart for the current one", introducedBy: "SACCHARIN", requires: ["workspacePills"] },
        { group: "WORKSPACES", target: "config", key: "workspaceNames", type: "string", label: "workspace names, separated by commas" },

        // ------------------------------------------------------------------ wallpaper
        { group: "WALLPAPER", target: "config", key: "wallpaperDir", type: "string", folder: true, label: "wallpaper folder (~/…)" },
        { group: "WALLPAPER", target: "config", key: "wallpaperTheme", type: "bool", label: "new wallpaper → new palette" },
        { group: "WALLPAPER", target: "config", key: "wallpaperThemeOpposite", type: "bool", label: "colours from the wallpaper: the other side (light on a dark picture, dark on a light one)", noPreset: true },
        { group: "WALLPAPER", target: "config", key: "presetWallpaper", type: "string", label: "the preset's desktop picture (assets/wallpapers)", editorOnly: true },
        { group: "WALLPAPER", target: "config", key: "presetScene", type: "string", label: "the preset's living desktop (a scene of SCRIM's)", editorOnly: true },
        { group: "BEHAVIOUR", target: "config", key: "calendarSync", type: "enum", options: ["manual", "15 min", "hourly", "6 hours"], label: "refresh subscriptions", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "calendarSources", type: "string", label: "calendars: .ics files or folders", sources: true, noPreset: true },      // added by a dialog, shown as a list (ROADMAP 84)
        { group: "WALLPAPER", target: "config", key: "wallpaperFromPreset", type: "bool", label: "show the preset's picture (off: your own wallpaper)", noPreset: true },

        // ------------------------------------------------------------------ critical warnings (services/Alerts.qml)
        { group: "ALERTS", target: "config", key: "alertsEnabled", type: "bool", label: "critical warnings in the bar", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertBattery", type: "int", min: 0, max: 30, label: "battery at or below (%; 0 never)", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertDisk", type: "int", min: 50, max: 100, label: "a disk full to (%; 100 never)", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertTemp", type: "int", min: 60, max: 120, label: "processor temperature at (°C)", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertSmart", type: "bool", label: "a disk reports it is failing (SMART)", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertOom", type: "bool", label: "a program was stopped for lack of memory", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertUnits", type: "bool", label: "a service failed", noPreset: true },


        // ------------------------------------------------------------------ NOX, the local agent: where the shell offers it (services/Nox.qml)
        { group: "NOX", target: "config", key: "noxDownloadDir", type: "string", folder: true, label: "where downloaded models go", noPreset: true },
        { group: "NOX", target: "config", key: "noxInLauncher", type: "bool", label: "in the launcher: ? asks NOX", noPreset: true },
        { group: "NOX", target: "config", key: "noxInFiles", type: "bool", label: "on a right click: Send to NOX (desktop, launcher, file manager)", noPreset: true },
        { group: "NOX", target: "config", key: "noxInStrata", type: "bool", label: "in STRATA: a summary of the day", noPreset: true },
        { group: "NOX", target: "config", key: "noxInSonar", type: "bool", label: "in FATHOM and the scanner: what a program is doing", noPreset: true },
        { group: "NOX", target: "config", key: "noxInSysadmin", type: "bool", label: "in SYSADMIN: ASK NOX about a view", noPreset: true },
        { group: "NOX", target: "config", key: "noxInZoriafs", type: "bool", label: "in ZORIAFS: expose safe /zoria view and confirm controls", noPreset: true },
        // NOX's own settings are in its window since 2026-12-22 (Ctrl+, there). These are what the shell had before; the
        // program asks for them at its first start (IPC nox about; then ~/.config/nox/nox.ini) and never writes them back.
        { group: "NOX", target: "config", key: "noxServer", type: "string", label: "llama-server address", noPreset: true, editorOnly: true },
        { group: "NOX", target: "config", key: "noxWorkspace", type: "string", folder: true, label: "folder it works in (empty: the folder of what you send)", noPreset: true, editorOnly: true },
        { group: "NOX", target: "config", key: "noxModel", type: "string", label: "model (empty: what the server serves)", noPreset: true, editorOnly: true },
        { group: "NOX", target: "config", key: "noxMode", type: "enum", label: "what it is for", options: ["general", "desktop", "code"], noPreset: true, editorOnly: true },
        { group: "NOX", target: "config", key: "noxWrite", type: "enum", label: "changing files", options: ["ask", "allow", "never"], noPreset: true, editorOnly: true },
        { group: "NOX", target: "config", key: "noxExec", type: "enum", label: "running commands (always in its sandbox)", options: ["ask", "allow", "never"], noPreset: true, editorOnly: true },
        { group: "NOX", target: "config", key: "noxOutside", type: "enum", label: "files outside its folder", options: ["ask", "allow", "never"], noPreset: true, editorOnly: true },
        { group: "NOX", target: "config", key: "noxModelDirs", type: "string", label: "more folders with models (a:b)", noPreset: true, editorOnly: true },
        { group: "NOX", target: "config", key: "noxServerArgs", type: "string", label: "llama-server options when NOX starts a model", noPreset: true, editorOnly: true },
        { group: "NOX", target: "config", key: "noxAutoStart", type: "bool", label: "start the last model when no server answers", noPreset: true, editorOnly: true },
        { group: "NOX", target: "config", key: "noxUnloadAfter", type: "int", min: 0, max: 120, step: 1, label: "free the model's memory after this many idle minutes (0: keep it)", noPreset: true, editorOnly: true },
        { group: "NOX", target: "config", key: "noxModelFile", type: "string", label: "the model last started here", noPreset: true, editorOnly: true },

        // ------------------------------------------------------------------ STRATA, the day journal (services/Journal.qml)
        { group: "STRATA", target: "config", key: "journal", type: "bool", label: "keep the day (on this computer only)", noPreset: true },
        { group: "STRATA", target: "config", key: "journalApps", type: "bool", label: "which application was in front (its name, never a title)", noPreset: true },
        { group: "STRATA", target: "config", key: "journalMusic", type: "bool", label: "what played", noPreset: true },
        { group: "STRATA", target: "config", key: "journalReminders", type: "bool", label: "remind me of tasks and habits that have a time", noPreset: true },
        { group: "STRATA", target: "config", key: "journalDir", type: "string", folder: true, label: "folder of your entries (~/…)", noPreset: true },
        // ------------------------------------------------------------------ LOCKET, the passwords and the keys (services/Locket.qml)
        { group: "LOCKET", target: "config", key: "locketClearSecs", type: "int", min: 5, max: 120, label: "a copied password is gone after (s)", noPreset: true },
        { group: "LOCKET", target: "config", key: "locketLength", type: "int", min: 12, max: 64, label: "generated passwords: length", noPreset: true },
        { group: "LOCKET", target: "config", key: "locketSymbols", type: "bool", label: "generated passwords: symbols too", noPreset: true },
        { group: "LOCKET", target: "config", key: "locketWarnDays", type: "int", min: 1, max: 365, label: "mark keys this many days before they end", noPreset: true },

        // ------------------------------------------------------------------ colors
        { group: "COLORS", target: "theme", key: "bg", type: "color", label: "background" },
        { group: "COLORS", target: "theme", key: "bgAlt", type: "color", label: "background alt" },
        { group: "COLORS", target: "theme", key: "bgRaised", type: "color", label: "background raised" },
        { group: "COLORS", target: "theme", key: "fg", type: "color", label: "text" },
        { group: "COLORS", target: "theme", key: "fgDim", type: "color", label: "text dim" },
        { group: "COLORS", target: "theme", key: "fgFaint", type: "color", label: "text faint" },
        { group: "COLORS", target: "theme", key: "line", type: "color", label: "frame" },
        { group: "COLORS", target: "theme", key: "lineDim", type: "color", label: "separator" },
        { group: "COLORS", target: "theme", key: "critical", type: "color", label: "critical" },
        { group: "COLORS", target: "theme", key: "amber", type: "color", label: "amber accent" },
        { group: "COLORS", target: "theme", key: "liveColor", type: "color", label: "live state colour (with live state in green)", introducedBy: "REDLINE" },
        { group: "COLORS", target: "theme", key: "surface", type: "color", label: "window / card / overlay body", introducedBy: "PORCELAIN" },
        { group: "COLORS", target: "theme", key: "desktop", type: "color", label: "empty desktop (transparent: same as the background)", introducedBy: "SLAB WORKSPACE" },
        { group: "LOOK", target: "theme", key: "shadowBlur", type: "int", min: 0, max: 60, label: "soft shadow blur (px, 0 = hard offset)", introducedBy: "PORCELAIN" },
        { group: "LOOK", target: "theme", key: "shadowDy", type: "int", min: 0, max: 30, label: "soft shadow offset (px)", introducedBy: "PORCELAIN" },
        { group: "COLORS", target: "theme", key: "bevelLight", type: "color", label: "bevel light edge (empty = derived)", introducedBy: "SLAB WORKSPACE" },
        { group: "COLORS", target: "theme", key: "bevelDark", type: "color", label: "bevel dark edge (empty = derived)", introducedBy: "SLAB WORKSPACE" },
        { group: "COLORS", target: "theme", key: "panel", type: "color", label: "bar and dock" },
        { group: "COLORS", target: "theme", key: "accent", type: "color", label: "accent (selection)" },
        { group: "COLORS", target: "theme", key: "onAccent", type: "color", label: "text on accent" },

        // ------------------------------------------------------------------ type
        { group: "TYPE", target: "theme", key: "font", type: "font", label: "mono font" },
        { group: "TYPE", target: "theme", key: "terminalFont", type: "font", label: "terminal monospace font" },
        { group: "TYPE", target: "theme", key: "fontDisplay", type: "font", label: "display font" },
        { group: "TYPE", target: "theme", key: "fontSmall", type: "int", min: 8, max: 24, label: "font small" },
        { group: "TYPE", target: "theme", key: "fontNormal", type: "int", min: 9, max: 28, label: "font normal" },
        { group: "TYPE", target: "theme", key: "fontLarge", type: "int", min: 10, max: 34, label: "font large" },
        { group: "TYPE", target: "theme", key: "fontClock", type: "int", min: 12, max: 48, label: "clock size" },

        // ------------------------------------------------------------------ ambience
        { group: "BAR", target: "config", key: "mediaPosition", type: "enum", label: "Track and wave position on bar", options: ["left", "center", "right"] },
        { group: "BAR", target: "config", key: "mediaSpectrumPosition", type: "enum", label: "Wave position relative to title", options: ["before", "after", "hidden"] },
        { group: "BAR", target: "config", key: "mediaTitleLimit", type: "int", label: "Track title character limit", min: 8, max: 160, step: 1 },
        { group: "AMBIENCE", target: "config", key: "crtEffects", type: "bool", label: "CRT scanlines + grain" },
        { group: "AMBIENCE", target: "config", key: "scanlineOpacity", type: "real", min: 0, max: 0.6, step: 0.01, label: "scanline strength" },
        { group: "AMBIENCE", target: "config", key: "grainOpacity", type: "real", min: 0, max: 0.2, step: 0.005, label: "grain strength" },
        { group: "AMBIENCE", target: "config", key: "typewriter", type: "bool", label: "typewriter headers" },
        { group: "AMBIENCE", target: "config", key: "typewriterSpeed", type: "int", min: 1, max: 60, label: "typewriter ms/char" },
        { group: "AMBIENCE", target: "config", key: "decrypt", type: "bool", label: "headers decrypt themselves (instead of typing)" },
        { group: "AMBIENCE", target: "config", key: "decryptSpeed", type: "int", min: 5, max: 80, label: "decrypt ms/step" },
        { group: "AMBIENCE", target: "config", key: "idleFadeSeconds", type: "int", min: 0, max: 900, step: 10, label: "thermoptic fade (s, 0 = off)" },
        { group: "AMBIENCE", target: "config", key: "visualizer", type: "bool", label: "audio visualizer" },
        { group: "AMBIENCE", target: "config", key: "visualizerDesktop", type: "bool", label: "desktop visualizer HUD" },
        { group: "AMBIENCE", target: "config", key: "visualizerSize", type: "int", min: 240, max: 1600, step: 20, label: "HUD size" },
        { group: "AMBIENCE", target: "config", key: "visualizerStyle", type: "enum", label: "visualizer style",
          options: ["bars", "mirror", "wave", "dots", "radial"] },
        { group: "WORKSPACES", target: "config", key: "desktopIconsOn", type: "bool", label: "desktop icons (volumes, home, trash)", introducedBy: "desktop icons" },
        { group: "WORKSPACES", target: "config", key: "desktopIconSide", type: "enum", label: "desktop icon edge", introducedBy: "desktop icons", options: ["right", "left"] },
        { group: "WORKSPACES", target: "config", key: "desktopIconItems", type: "list", label: "desktop icon items (volumes, home, trash)", introducedBy: "desktop icons" },
        { group: "WORKSPACES", target: "config", key: "desktopFiles", type: "list", label: "file shortcuts on the desktop", editorOnly: true, noPreset: true },
        { group: "WORKSPACES", target: "config", key: "desktopShortcuts", type: "list", label: "applications on the desktop (desktop ids)", editorOnly: true, noPreset: true },
        { group: "COLORS", target: "config", key: "ownPalettes", type: "map", label: "palettes of your own", editorOnly: true, noPreset: true },
        { group: "LOOK", target: "config", key: "iconOverrides", type: "map", label: "your own pictures for applications", editorOnly: true, noPreset: true },
        { group: "WORKSPACES", target: "config", key: "desktopIconLabels", type: "bool", label: "desktop icon labels" },
        { group: "WORKSPACES", target: "config", key: "desktopIconSize", type: "int", min: 24, max: 96, step: 4, label: "desktop icon size", introducedBy: "desktop icons" },
        { group: "LOOK", target: "config", key: "liveGreen", type: "bool", label: "live state in green", introducedBy: "AURORA GLASS" },
        { group: "BAR", target: "config", key: "barCenterClock", type: "bool", label: "hour centred between two sunburst fans", introducedBy: "MIDNIGHT" },
        { group: "LOOK", target: "config", key: "borderGradient", type: "list", label: "edge gradient (two colours)", introducedBy: "AURORA GLASS" },
        { group: "LOOK", target: "config", key: "borderDash", type: "int", min: 0, max: 12, label: "dashed panel frames: dash length in px (0 = solid)", introducedBy: "REDLINE" },
        { group: "LOOK", target: "config", key: "appearance", type: "enum", label: "appearance (PORCELAIN colours)", introducedBy: "PORCELAIN", options: ["light", "dark", "auto"] },
        { group: "AMBIENCE", target: "config", key: "glow", type: "real", min: 0, max: 1, step: 0.05, label: "neon glow", introducedBy: "NEON NOIR" },
        { group: "COLORS", target: "config", key: "glowColor", type: "color", label: "glow colour", introducedBy: "NEON NOIR" },
        { group: "COLORS", target: "theme", key: "bracketInk", type: "color", label: "HUD corner marks (transparent: the text colour)", introducedBy: "NET DIVE" },
        { group: "COLORS", target: "theme", key: "meterFill", type: "color", label: "smooth meters (transparent: the accent)", introducedBy: "CIRRUS" },
        { group: "AMBIENCE", target: "config", key: "auroraOn", type: "bool", label: "aurora ribbons over the desktop", introducedBy: "AURORA GLASS" },
        { group: "AMBIENCE", target: "config", key: "auroraSpeed", type: "real", min: 0.25, max: 3, step: 0.25, label: "aurora speed", introducedBy: "AURORA GLASS" },
        { group: "COLORS", target: "config", key: "auroraA", type: "color", label: "aurora colour 1", introducedBy: "AURORA GLASS" },
        { group: "COLORS", target: "config", key: "auroraB", type: "color", label: "aurora colour 2", introducedBy: "AURORA GLASS" },
        { group: "LOOK", target: "config", key: "flatBorders", type: "bool", label: "hairline borders on flat surfaces", introducedBy: "POLAR LIGHT" },
        { group: "LOOK", target: "config", key: "tonal", type: "bool", label: "soft controls: tinted hover, filled tiles, icons and sentence case", introducedBy: "STANDARD" },
        { group: "BAR", target: "config", key: "panelTasks", type: "bool", label: "task buttons in the top panel", introducedBy: "BLACK/RED" },
        { group: "BAR", target: "config", key: "barClockOrnaments", type: "bool", label: "fans beside the centred clock", introducedBy: "MIDNIGHT" },
        { group: "BAR", target: "config", key: "panelTaskGroup", type: "bool", label: "one task button per application (off: one per window, with its title)", introducedBy: "BLACK/RED" },
        { group: "BAR", target: "config", key: "launcherLabel", type: "string", label: "words on the launcher button", introducedBy: "BLACK/RED" },
        { group: "BAR", target: "config", key: "panelTaskPins", type: "bool", label: "pinned launchers among the task buttons (off: open windows only)", introducedBy: "BLACK/RED" },
        // ---- the compositor's own settings: each is shown only in a session of that compositor
        { group: "BEHAVIOUR", target: "config", key: "hyprLayout", type: "enum", label: "Hyprland: window layout (floating = tiling off)", options: ["preset", "dwindle", "master", "scrolling", "floating"], only: "hyprland", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "hyprGapsIn", type: "int", min: -1, max: 60, label: "Hyprland: gap between windows (-1: the preset's)", only: "hyprland", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "hyprGapsOut", type: "int", min: -1, max: 60, label: "Hyprland: gap at the screen edge (-1: the preset's)", only: "hyprland", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "hyprBlur", type: "enum", label: "Hyprland: blur", options: ["preset", "on", "off"], only: "hyprland", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "hyprAnimations", type: "bool", label: "Hyprland: window animations", only: "hyprland", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "hyprFollowMouse", type: "bool", label: "Hyprland: focus follows the pointer", only: "hyprland", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "wfTiling", type: "enum", label: "Wayfire: tile windows", options: ["preset", "on", "off"], only: "wayfire", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "wfAnimations", type: "bool", label: "Wayfire: window animations", only: "wayfire", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "wfWobbly", type: "bool", label: "Wayfire: wobbly windows", only: "wayfire", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "wfFollowFocus", type: "bool", label: "Wayfire: focus follows the pointer", only: "wayfire", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "screensaverMinutes", type: "int", min: 0, max: 120, label: "screensaver after (minutes; 0 = never)", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "screensaverStyle", type: "enum", label: "screensaver", options: ["clock", "starfield", "bounce", "blank"], noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "screensaverText", type: "string", label: "the bouncing word (empty: ZORIA)", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "snowMode", type: "enum", options: ["off", "on", "winter"], label: "desktop snow", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "snowDensity", type: "int", min: 10, max: 100, label: "flakes per megapixel", noPreset: true, requires: ["unless:snowMode=off"] },
        { group: "BEHAVIOUR", target: "config", key: "snowCat", type: "bool", label: "cat on a sled", noPreset: true, requires: ["unless:snowMode=off"] },
        { group: "BEHAVIOUR", target: "config", key: "desktopHare", type: "bool", label: "desktop rabbit", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "hareName", type: "string", label: "rabbit's name", noPreset: true, requires: ["config:desktopHare"] },
        { group: "BEHAVIOUR", target: "config", key: "hareHead", type: "enum", options: ["nothing", "hat", "nightcap", "headphones", "glasses", "pointed hat", "beret", "lamp", "hood", "wreath", "crown"], label: "on the rabbit's head", noPreset: true, requires: ["config:desktopHare"] },
        { group: "BEHAVIOUR", target: "config", key: "hareBody", type: "enum", options: ["nothing", "scarf", "jumper", "cloak", "bell", "raincoat", "satchel", "ruff", "wings"], label: "on the rabbit's back", noPreset: true, requires: ["config:desktopHare"] },
        { group: "BEHAVIOUR", target: "config", key: "hareDye", type: "enum", options: ["own", "red", "blue", "green", "violet", "bone", "black"], label: "colour of the rabbit's clothes", noPreset: true, requires: ["config:desktopHare"] },
        { group: "BEHAVIOUR", target: "config", key: "hareDresses", type: "bool", label: "the rabbit dresses itself", noPreset: true, requires: ["config:desktopHare"] },
        { group: "BEHAVIOUR", target: "config", key: "hareSide", type: "enum", options: ["left", "right"], label: "side the rabbit lives on", noPreset: true, requires: ["config:desktopHare"] },
        { group: "BEHAVIOUR", target: "config", key: "hareSize", type: "int", min: 2, max: 6, label: "size of the rabbit on the desktop", noPreset: true, requires: ["config:desktopHare"] },
        { group: "BEHAVIOUR", target: "config", key: "penguins", type: "bool", label: "penguins on the windows", nativeOnly: true, noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "penguinCount", type: "int", min: 1, max: 40, label: "how many penguins", nativeOnly: true, noPreset: true, requires: ["config:penguins"] },
        { group: "BEHAVIOUR", target: "config", key: "desktopHints", type: "bool", label: "key hints on the empty desktop" },
        { group: "BEHAVIOUR", target: "config", key: "desktopMenuItems", type: "list", label: "Desktop right-click menu", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "desktopMiddleWindows", type: "bool", label: "Middle-click the desktop for a window list", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "desktopLeftClick", type: "enum", label: "Left-click the desktop", options: ["edit", "none"], noPreset: true },
        { group: "WORKSPACES", target: "config", key: "desktopWidgets", type: "list", label: "widgets on the desktop", editorOnly: true, noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "ringButton", type: "enum", label: "window ring under the pointer: middle button, Super + middle button, or off", options: ["middle", "super", "off"], nativeOnly: true, noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "switcherStyle", type: "enum", label: "Wayfire: Alt+Tab (list: a classic vertical list)", options: ["list", "native"], only: "wayfire", noPreset: true },
        { group: "LOOK", target: "config", key: "frost", type: "real", min: 0, max: 1, step: 0.05, label: "frosted bar and floating panels", introducedBy: "POLAR LIGHT" },
        { group: "LOOK", target: "config", key: "cornerCut", type: "int", min: 0, max: 24, label: "cut corners on square panels (0 = none)", introducedBy: "GHOST" },
        { group: "COLORS", target: "config", key: "edgeLight", type: "color", label: "light along each panel's top edge (transparent: none)", introducedBy: "SLAB WORKSPACE" },
        { group: "BAR", target: "config", key: "barRule", type: "bool", label: "status line in the accent colour along the bar", introducedBy: "STANDARD" },
        { group: "BAR", target: "config", key: "launcherDot", type: "bool", label: "the launcher button as a red dot", introducedBy: "ATTACHE" },
        { group: "BAR", target: "config", key: "statusLeds", type: "bool", label: "hardware status LED strip on the bar", introducedBy: "ATTACHE" },
        { group: "LOOK", target: "config", key: "arcana", type: "bool", label: "tarot cards and aces", introducedBy: "VESPER" },
        { group: "LOOK", target: "config", key: "checkerTrim", type: "bool", label: "warped chessboard trim and pocket-watch ornaments", introducedBy: "WONDERLAND" },
        { group: "LOOK", target: "config", key: "slabRule", type: "color", label: "the rule under a slab (transparent: the accent colour)", introducedBy: "ATTACHE" },
        { group: "BAR", target: "config", key: "ribs", type: "bool", label: "ribbed grille in the middle of the bar", introducedBy: "PORCELAIN" },
        { group: "AMBIENCE", target: "config", key: "glitch", type: "bool", label: "arrival glitch (a 120 ms chromatic offset on notices)", introducedBy: "NEON NOIR" },
        { group: "LOOK", target: "config", key: "bevelDepth", type: "int", min: 1, max: 4, label: "bevel depth (px)", introducedBy: "SLAB WORKSPACE" },
        { group: "PARTS", target: "config", key: "frameFrom", type: "string", label: "native frame comes from preset", editorOnly: true, introducedBy: "PARTS" },
        { group: "PARTS", target: "config", key: "toolkitFrom", type: "string", label: "toolkit and icons come from preset", editorOnly: true, introducedBy: "PARTS" },
        { group: "PARTS", target: "config", key: "presetName", type: "string", label: "the preset last applied", editorOnly: true, noPreset: true, introducedBy: "PARTS" },
        // 7.7 cart: games started from CART in gamescope (services/Cart.qml)
        { group: "BEHAVIOUR", target: "config", key: "cartGamescope", type: "bool", label: "CART: games run in gamescope", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "cartGamescopeFull", type: "bool", label: "CART: gamescope full screen", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "cartGamescopeScale", type: "enum", options: ["fit", "stretch", "integer"], label: "CART: gamescope scaling", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "cartGamescopeFps", type: "int", min: 0, max: 360, label: "CART: gamescope frame limit (0: none)", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "cartGamescopeGames", type: "map", label: "CART: each game's own gamescope choice", editorOnly: true, noPreset: true },
        { group: "SOUND", target: "config", key: "audioAppVolumes", type: "map", label: "the volume of each application", editorOnly: true, noPreset: true },
        { group: "SESSION", target: "config", key: "cartAtStart", type: "bool", label: "start in CART, the couch screen (leaving it reaches the desktop)", noPreset: true },
        { group: "SESSION", target: "config", key: "cartPadGuide", type: "bool", label: "the gamepad's guide button opens CART from the desktop", noPreset: true },
        { group: "SESSION", target: "config", key: "cartMusicKeeps", type: "bool", label: "CART's music keeps playing when CART is left", noPreset: true },
        { group: "PARTS", target: "config", key: "welcomeDone", type: "bool", label: "the first-run welcome was closed", editorOnly: true, noPreset: true, introducedBy: "PARTS" },
        { group: "CONTROL", target: "config", key: "prefsPanes", type: "bool", label: "settings window: an icon row chooses the pane", introducedBy: "SLAB WORKSPACE" },
        { group: "BEHAVIOUR", target: "config", key: "reducedMotion", type: "bool", label: "reduced motion" },
        { group: "AMBIENCE", target: "config", key: "aeroGloss", type: "real", min: 0, max: 0.75, step: 0.01, label: "glass gloss" },
        { group: "AMBIENCE", target: "config", key: "glassTint", type: "color", label: "glass tint (#RRGGBB)", introducedBy: "CIRRUS" },
        { group: "AMBIENCE", target: "config", key: "glassTintAlpha", type: "real", min: 0.3, max: 0.9, step: 0.01, label: "glass tint opacity", introducedBy: "CIRRUS" },
        { group: "AMBIENCE", target: "config", key: "glassHighlightBand", type: "bool", label: "glass diagonal highlight band", introducedBy: "CIRRUS" },
        { group: "AMBIENCE", target: "config", key: "frameVariant", type: "enum", label: "glass frame colour", introducedBy: "CIRRUS",
          options: ["Sky", "Twilight", "Sea", "Leaf", "Lime", "Pumpkin", "Blush", "Violet", "Slate", "Frost"] },
        { group: "AMBIENCE", target: "config", key: "glowFromIcon", type: "bool", label: "taskbar glow follows the icon's colour", introducedBy: "CIRRUS" },
        { group: "AMBIENCE", target: "config", key: "jumpLists", type: "bool", label: "right-click task menus", introducedBy: "CIRRUS" },
        { group: "AMBIENCE", target: "config", key: "blurFallback", type: "enum", label: "glass blur request", introducedBy: "CIRRUS",
          options: ["protocol", "none"] },
        { group: "AMBIENCE", target: "config", key: "aeroGlowTint", type: "color", label: "glow tint (#RRGGBB)" },
        { group: "AMBIENCE", target: "config", key: "aeroStartOrb", type: "bool", label: "glass start button" },

        // ------------------------------------------------------------------ behaviour
        { group: "BEHAVIOUR", target: "config", key: "notifTimeout", type: "int", min: 1000, max: 30000, step: 500, label: "notification time (ms)" },
        { group: "BEHAVIOUR", target: "config", key: "notifMaxPopups", type: "int", min: 1, max: 10, label: "popups at once" },
        { group: "BEHAVIOUR", target: "config", key: "notifHistoryMax", type: "int", min: 10, max: 500, step: 10, label: "history kept" },
        { group: "BEHAVIOUR", target: "config", key: "notifMuted", type: "list", label: "muted applications (no popups)", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "notificationColorImages", type: "bool", label: "colour notification images" },
        { group: "BEHAVIOUR", target: "config", key: "notificationScrollable", type: "bool", label: "scroll long notifications" },
        { group: "BEHAVIOUR", target: "config", key: "notificationStyle", type: "enum", label: "notification construction",
          options: ["hud", "toast", "balloon", "dialog", "motif"] },
        { group: "CONTROL", target: "config", key: "mediaBrowsers", type: "bool", label: "browsers as media players", noPreset: true },
        { group: "CONTROL", target: "config", key: "controlStyle", type: "enum", label: "control panel layout",
          options: ["hud", "compact", "classic", "dashboard", "cards", "looking-glass"] },
        { group: "CONTROL", target: "config", key: "controlScan", type: "bool", label: "your identity scan in the control panel", noPreset: true },
        { group: "CONTROL", target: "config", key: "quickToggles", type: "modules", label: "quick toggles", editorOnly: true },
        { group: "BEHAVIOUR", target: "config", key: "mediaColorArt", type: "bool", label: "colour album art" },
        { group: "BEHAVIOUR", target: "config", key: "mediaScrollText", type: "bool", label: "scroll long media text" },
        { group: "BEHAVIOUR", target: "config", key: "osdEnabled", type: "bool", label: "volume / brightness OSD" },
        { group: "BEHAVIOUR", target: "config", key: "sleepLockLid", type: "bool", label: "no-sleep also ignores the lid" },
        { group: "BEHAVIOUR", target: "config", key: "nightTemperature", type: "int", min: 2500, max: 6500, step: 100, label: "night light (K)" },
        { group: "BEHAVIOUR", target: "config", key: "clipboardPersist", type: "bool", label: "keep clipboard after app exits" },
        { group: "BEHAVIOUR", target: "config", key: "adminEmbeddedTerminal", type: "bool", label: "native admin PTYs" },
        { group: "BEHAVIOUR", target: "config", key: "timerKeepAwake", type: "bool", label: "countdown keeps the machine awake" },
        { group: "BEHAVIOUR", target: "config", key: "downloadParallel", type: "int", min: 1, max: 8, label: "parallel downloads (SIPHON has its own since 2026-12-22, at the foot of its window)", noPreset: true, editorOnly: true },
        { group: "BEHAVIOUR", target: "config", key: "supportNote", type: "bool", label: "a word about support, twice a year", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "sonarNewHosts", type: "bool", label: "FATHOM: tell me when a program reaches a host for the first time", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "netAlertMbps", type: "real", min: 0, max: 200, step: 1, label: "upload alert (Mb/s, 0 = off)" },

        // ------------------------------------------------------------------ lock screen
        { group: "LOCK", target: "config", key: "lockScan", type: "bool", label: "identity scan: the shell locks the screen itself (GHOST)", nativeOnly: true },
        { group: "BEHAVIOUR", target: "config", key: "wallpaperDetails", type: "bool", label: "wallpapers that move", nativeOnly: true, noPreset: true },
        { group: "LOCK", target: "config", key: "lockFollowTheme", type: "bool", label: "lock screen follows this theme", kdeOnly: true },
        { group: "LOCK", target: "config", key: "lockShowMedia", type: "bool", label: "show what is playing", kdeOnly: true },
        { group: "LOCK", target: "config", key: "lockShowBattery", type: "bool", label: "show the battery", kdeOnly: true },
        { group: "LOCK", target: "config", key: "lockShowNotifCount", type: "bool", label: "show how many notifications wait", kdeOnly: true },
        { group: "LOCK", target: "config", key: "lockShowLayout", type: "bool", label: "show the keyboard layout", kdeOnly: true },

        // ------------------------------------------------------------------ capture
        { group: "CAPTURE", target: "config", key: "screenshotDir", type: "string", folder: true, label: "screenshots (~/…)" },
        { group: "CAPTURE", target: "config", key: "screenshotText", type: "bool", label: "read the text in screenshots (needs tesseract)", noPreset: true },
        { group: "CAPTURE", target: "config", key: "recordDir", type: "string", folder: true, label: "recordings (~/…)" },
        { group: "CAPTURE", target: "config", key: "recordFps", type: "int", min: 15, max: 144, label: "recording fps" },
        { group: "CAPTURE", target: "config", key: "recordSound", type: "bool", label: "record the sound too (what the speakers play, not the microphone)", noPreset: true },
        { group: "CAPTURE", target: "config", key: "gifWidth", type: "int", min: 160, max: 1600, step: 20, label: "gif width" },
        { group: "CAPTURE", target: "config", key: "gifFps", type: "int", min: 5, max: 30, label: "gif fps" },

        // ------------------------------------------------------------------ KDE input (user level)
        { group: "INPUT", target: "kde", key: "cursorTheme", type: "enum", label: "cursor theme", options: root.cursorThemes },
        { group: "LOOK", target: "kde", key: "iconTheme", type: "icon", label: "Icon theme" },
        { group: "LOOK", target: "config", key: "avatar", type: "string", label: "your picture (a path; empty = ~/.face or the account's)", noPreset: true, editorOnly: true },      // chosen by a click on the picture, and framed there
        { group: "LOOK", target: "config", key: "shellIconTheme", type: "shellicon", label: "Shell icon theme (not KDE)", noPreset: true,
          introducedBy: "CIRRUS" },
        { group: "INPUT", target: "kde", key: "cursorSize", type: "enum", label: "cursor size", options: ["16", "24", "32", "48", "64"] },
        { group: "INPUT", target: "kde", key: "repeatDelay", type: "int", min: 150, max: 1200, step: 25, label: "key repeat delay (ms)" },
        { group: "INPUT", target: "kde", key: "repeatRate", type: "int", min: 5, max: 100, label: "key repeat rate (/s)" },
        { group: "INPUT", target: "kde", key: "numlock", type: "enum", label: "num lock at login", options: ["on", "off", "leave"] },
        { group: "INPUT", target: "kde", key: "doubleClick", type: "int", min: 150, max: 900, step: 25, label: "double click (ms)" },
        { group: "INPUT", target: "kde", key: "pointerSpeed", type: "int", min: -100, max: 100, step: 5, label: "pointer speed (%; 0 = as the mouse sends it)", nativeOnly: true },
        { group: "INPUT", target: "kde", key: "mouseAccel", type: "enum", label: "pointer acceleration", options: ["flat", "adaptive"], nativeOnly: true },
        { group: "INPUT", target: "kde", key: "scrollSpeed", type: "int", min: 25, max: 400, step: 25, label: "scrolling speed (%)", nativeOnly: true },
        { group: "INPUT", target: "kde", key: "naturalScroll", type: "enum", label: "natural (inverted) scrolling", options: ["off", "on"], nativeOnly: true },
        { group: "INPUT", target: "kde", key: "gestures", type: "enum", label: "touchpad gestures (swipe sideways to switch desktops)",
          options: ["on", "off"], nativeOnly: true, requires: [], unavailableOn: "labwc" },
        { group: "INPUT", target: "kde", key: "workspaceWrap", type: "enum", label: "workspaces wrap around: past the last one comes the first (Meta+Ctrl+Arrows)",
          options: ["on", "off"], nativeOnly: true },
        { group: "INPUT", target: "kde", key: "gestureFingers", type: "enum", label: "fingers for a gesture", options: ["3", "4"], nativeOnly: true, unavailableOn: "labwc" },
        { group: "INPUT", target: "kde", key: "gestureUp", type: "enum", label: "swipe up", options: root.gestureActions, nativeOnly: true, unavailableOn: "labwc" },
        { group: "INPUT", target: "kde", key: "gestureDown", type: "enum", label: "swipe down", options: root.gestureActions, nativeOnly: true, unavailableOn: "labwc" },
        { group: "INPUT", target: "kde", key: "gesturePinchIn", type: "enum", label: "pinch in", options: root.gestureActions, nativeOnly: true, unavailableOn: "labwc" },
        { group: "INPUT", target: "kde", key: "gesturePinchOut", type: "enum", label: "pinch out", options: root.gestureActions, nativeOnly: true, unavailableOn: "labwc" },
        { group: "INPUT", target: "kde", key: "layouts", type: "string", label: "keyboard layouts (pl,us)", editorOnly: true },      // picked by name (modules/settings/KeyboardLayouts.qml)
        { group: "INPUT", target: "kde", key: "variants", type: "string", label: "layout variants (,dvorak)", editorOnly: true },
        { group: "INPUT", target: "kde", key: "metaKey", type: "enum", label: "Meta alone opens",
          options: Compositor.nativeSession ? ["shell", "none"] : ["shell", "plasma", "none"] },
        { group: "INPUT", target: "kde", key: "switchKey", type: "enum", label: "layout switch",
          options: ["none", "grp:alt_shift_toggle", "grp:ctrl_shift_toggle", "grp:win_space_toggle", "grp:caps_toggle", "grp:alt_caps_toggle"] },

        // ------------------------------------------------------------------ paths & apps
        { group: "PATHS", target: "config", key: "terminal", type: "string", label: "terminal", choices: ["alacritty", "foot", "kitty", "konsole"] },
        { group: "PATHS", target: "config", key: "fileManager", type: "enum", label: "file manager (what Documents, Pictures, FOLDER and the like open in)",
          options: ["zoria-files", "system", "nemo", "dolphin", "thunar", "pcmanfm-qt", "nautilus"], noPreset: true },      // picked, not typed (ROADMAP 72, 84)
        { group: "PATHS", target: "config", key: "notesDir", type: "string", folder: true, label: "notes (~/…)" },
        { group: "PATHS", target: "config", key: "downloadDir", type: "string", folder: true, label: "downloads (~/…; SIPHON has its own since 2026-12-22)", noPreset: true, editorOnly: true },

    ]

    // Whole looks, each written out in full in presets/<name>.json (presets/index.json gives their order), so applying one
    // always lands on exactly the same desktop no matter what was set before. zoria-helper adapter presets reads the same files.
    FileView { id: presetIndex; path: Quickshell.shellPath("presets/index.json"); blockLoading: true }
    Instantiator {
        id: presetFiles
        model: { try { return JSON.parse(presetIndex.text()) } catch (e) { return [] } }
        delegate: FileView { required property string modelData; path: Quickshell.shellPath("presets/" + modelData + ".json"); blockLoading: true }
    }
    readonly property var builtinPresets: {
        const out = []
        for (let i = 0; i < presetFiles.count; i++) {
            const f = presetFiles.objectAt(i)
            if (!f) continue
            try { const p = JSON.parse(f.text()); if (root.offeredHere(p)) out.push(p) } catch (e) { console.warn("presets/" + f.modelData + ".json: " + e) }
        }
        return out
    }
    // A preset may be for one kind of machine only (ATTACHE, ROADMAP 31: `"onlyOn": "dmi:<word>"`): it exists only where the
    // machine says it is one, in what the firmware calls its family or version (read without root); elsewhere it is not in
    // the gallery, the welcome or TUNER at all. ZORIA_DMI stands in for the firmware (tests, and a look at it elsewhere).
    FileView { id: dmiFamily; path: "/sys/class/dmi/id/product_family"; blockLoading: true; printErrors: false }
    FileView { id: dmiVersion; path: "/sys/class/dmi/id/product_version"; blockLoading: true; printErrors: false }
    readonly property string machine: (Quickshell.env("ZORIA_DMI") || (dmiFamily.text() + " " + dmiVersion.text())).toLowerCase()
    function offeredHere(p) {
        const only = String((p && p.onlyOn) || "")
        return !only.startsWith("dmi:") || machine.indexOf(only.slice(4).toLowerCase()) >= 0
    }
    // GHOST (formerly MAXIMALIST) is the shell's own look; the colour packs take a colour another preset does not set from it
    readonly property var maximalist: (builtinPresets.find(p => p.name === "GHOST") || { values: {} }).values

    property var customPresets: []
    property var presetHistory: []
    property var presetMemory: ({})
    function rememberCurrentPreset() {
        if (!captured || !presetByName(Config.presetName)) return
        presetMemory = PresetMemory.remember(presetMemory, Config.presetName, overrides())
    }
    // A preset stays until REVERT is pressed (the C11 countdown is gone, tests/safeapply.py); the undo history lives in
    // presets.json because applying reloads the shell.
    property string presetStatus: ""
    readonly property bool canRevertPreset: presetHistory.length > 0
    readonly property var presets: builtinPresets.concat(customPresets)
    // The families (PRESETS D26; VESPER the seventh, D38): a preset with no variantOf heads one, the presets that name it are its variants. The
    // gallery shows the heads with their variants as a row of choices; every preset still exists and applies as before.
    readonly property var families: builtinPresets.filter(p => !p.variantOf).map(c => ({
        name: c.name, group: c.group || "", head: c,
        members: [c].concat(builtinPresets.filter(p => p.variantOf === c.name))
    }))
    function familyOf(name) {
        const p = presets.find(x => x.name === name)
        return p ? (p.variantOf || (p.custom ? "" : p.name)) : ""
    }

    function fullState() {
        const out = {}
        for (const item of schema) {
            if (item.target === "system" || item.target === "kde" || item.key === "enabledPlugins" || item.noPreset) continue
            const value = get(item)
            // a colour is a QColor object here: JSON.stringify writes it as {}, so the saved snapshot (presets.json: the
            // undo history, custom presets) came back black. Keep the text form.
            out[id(item)] = item.type === "color" ? String(value) : Array.isArray(value) ? value.slice() : value
        }
        return out
    }
    // While a whole set of values is written (a preset, a revert, a slot, imported changes), the knobs that recolour other
    // knobs (appearance, frame variant) must not fire: the set already holds the colours it wants. A revert writes
    // every knob, defaults included, so without this a default would repaint the restored state.
    property bool bulk: false
    // A knob that only does something in a KDE session (it feeds Plasma's locker, KDE's colour scheme, ...) is left out
    // of the settings pages on Hyprland, Wayfire and labwc instead of being shown as a switch that does nothing.
    function shown(item) {
        if (item.key === "qtPreset" || item.key === "gtkPreset") return Compositor.hyprland || Compositor.wayfire
        return !(item.kdeOnly && Compositor.nativeSession) && !(item.nativeOnly && !Compositor.nativeSession) && (!item.only || item.only === Compositor.backend) }
    function applyPresetValues(values) {
        if (forward("applyPresetValues", arguments)) return true
        const plugins = Config.enabledPlugins.slice()
        resetAll()
        set(schema.find(i => i.key === "enabledPlugins"), plugins)
        const byId = {}
        for (const item of schema) byId[id(item)] = item
        bulk = true
        try {
            for (const key in values) {
                const item = byId[key]
                if (item) set(item, values[key])
            }
        } finally {
            bulk = false
        }
    }
    // What a preset says for the app icons, unless the user chose otherwise (presetIcons): "icons" keeps the colour icons
    // where the preset recolours them in its ink, "system" also follows the desktop's icon theme.
    function presetIconStyle(fromPreset) {
        return Config.presetIcons !== "preset" && fromPreset === "mono" ? "theme" : fromPreset
    }
    function applyPresetIcons(v) {
        const p = presets.find(x => x.name === Config.presetName)
        const said = p && p.values && p.values["config.iconStyle"] !== undefined ? p.values["config.iconStyle"] : Config.iconStyle
        const style = schema.find(i => i.target === "config" && i.key === "iconStyle")
        if (v === "preset") { if (said !== Config.iconStyle) set(style, said) }
        else if (Config.iconStyle === "mono") set(style, "theme")
        if (v === "system" && Config.shellIconTheme !== "") chooseShellIcons("@kde")
    }
    function applyPreset(preset) {
        if (forward("applyPreset", arguments)) return true
        if (settingsError || !preset || !preset.values) return
        presetHistory = [Object.assign(fullState(), { "config.presetName": Config.presetName })].concat(presetHistory).slice(0, 10)       // REVERT goes back to this
        rememberCurrentPreset()
        switchTo(PresetMemory.resolve(presetMemory, preset), "applied " + preset.name + " · previous state available")
    }
    // A switch writes the settings the next shell starts from and reloads at once. Nothing is restyled live first: that
    // took 60-740 ms of morphing through half-old, half-new states, then a fixed 1.2 s wait, all thrown away by the
    // reload (2.0-2.6 s in all; now the reload alone). What a preset does not own (noPreset) is carried over; the new
    // shell pushes the look out to GTK, Qt, the compositor and the terminal once it is up (pushAfterReload).
    function switchTo(presetValues, status) {
        if (settingsError) { presetStatus = settingsError; return }
        const byId = {}
        for (const item of schema) byId[id(item)] = item
        const next = {}
        for (const item of schema) if (item.noPreset && values.hasOwnProperty(id(item))) next[id(item)] = values[id(item)]
        if (Config.enabledPlugins.length) next["config.enabledPlugins"] = Config.enabledPlugins.slice()
        for (const key in presetValues) {
            const item = byId[key]
            // noPreset values stay as they are, except the name of the preset itself (and a revert carries the old one)
            if (!item || item.target === "system" || item.target === "kde" || (item.noPreset && key !== "config.presetName")) continue
            const v = coerce(item, key === "config.iconStyle" ? presetIconStyle(presetValues[key]) : presetValues[key])
            next[key] = item.type === "color" ? String(v) : Array.isArray(v) ? v.slice() : v
        }
        values = next
        file.setText(SettingsFile.encode(next))
        pushAfterReload = true
        savePresetData()
        presetStatus = status
        Themes.current = ""
        Themes.save()
        presetReload.restart()
    }
    property bool pushAfterReload: false
    Timer { id: presetReload; interval: 30; onTriggered: { file.waitForJob(); presetFile.waitForJob(); Themes.waitForSave(); ShellLock.reload(true) } }
    function revertPreset() {
        if (forward("revertPreset", arguments)) return true
        if (settingsError || presetHistory.length === 0) return false
        rememberCurrentPreset()
        const state = presetHistory[0]
        presetHistory = presetHistory.slice(1)
        switchTo(state, "restored the previous state")
        return true
    }
    function saveCustomPreset(name) {
        if (forward("saveCustomPreset", arguments)) return true
        const n = String(name || "").trim()
        if (n === "") { presetStatus = "give the preset a name"; return false }
        const upper = n.toUpperCase()
        if (builtinPresets.some(p => p.name.toUpperCase() === upper)) {
            presetStatus = "a built-in preset already has that name"
            return false
        }
        const item = { name: n, about: "user preset · complete saved state", values: fullState(), custom: true }
        for (const old of customPresets) if (old.name.toUpperCase() === upper)
            presetMemory = PresetMemory.remember(presetMemory, old.name, [])
        customPresets = customPresets.filter(p => p.name.toUpperCase() !== upper).concat([item])
        savePresetData()
        presetStatus = "saved custom preset " + n
        return true
    }
    function deleteCustomPreset(name) {
        if (forward("deleteCustomPreset", arguments)) return true
        const n = String(name || "").toUpperCase()
        const next = customPresets.filter(p => p.name.toUpperCase() !== n)
        if (next.length === customPresets.length) return false
        for (const old of customPresets) if (old.name.toUpperCase() === n)
            presetMemory = PresetMemory.remember(presetMemory, old.name, [])
        customPresets = next
        savePresetData()
        presetStatus = "deleted custom preset " + name
        return true
    }
    function savePresetData() {
        if (presetFile.loadedOnce && !remote)
            presetFile.setText(JSON.stringify({ custom: customPresets, history: presetHistory, memory: presetMemory, pushAfterReload: pushAfterReload }, null, 2) + "\n")
    }

    readonly property var groups: {
        const out = []
        for (const it of schema) if (out.indexOf(it.group) < 0) out.push(it.group)
        return out
    }
    function itemsOf(group) { return schema.filter(i => i.group === group) }

    function object(target) { return target === "theme" ? Theme : Config }
    // Scaled properties keep their unscaled preset value in `base*` so uiScale multiplies them live without marking preset rows dirty.
    readonly property var scaledBaseProp: ({
        "theme.fontSmall": "baseFontSmall", "theme.fontNormal": "baseFontNormal",
        "theme.fontLarge": "baseFontLarge", "theme.fontClock": "baseFontClock",
        "theme.gap": "baseGap", "theme.pad": "basePad",
        "config.barHeight": "baseBarHeight", "config.panelIconSize": "basePanelIconSize", "config.dockIconSize": "baseDockIconSize",
        "config.launcherWidth": "baseLauncherWidth", "config.launcherHeight": "baseLauncherHeight",
        "config.launcherWideWidth": "baseLauncherWideWidth", "config.launcherWideHeight": "baseLauncherWideHeight"
    })
    function propName(item) { return scaledBaseProp[id(item)] || item.key }
    property var kde: ({})           // KDE's own input settings (read through the script)
    property var cursorThemes: ["breeze_cursors"]
    property var iconThemes: [{ value: "breeze", label: "Breeze" }]
    readonly property var iconChoices: [{value: "@mono", label: "Mono — recolour selected set"}, {value: "@native", label: "Native — ZORIA tiles"}].concat(iconThemes)
    function chooseIcons(value) {
        const mode = schema.find(i => i.target === "config" && i.key === "iconStyle")
        set(mode, value === "@mono" ? "mono" : value === "@native" ? "native" : "theme")
        if (!value.startsWith("@")) set(schema.find(i => i.target === "kde" && i.key === "iconTheme"), value)
    }
    // The shell's own icon theme: independent of KDE. The choice is written to a state file that the session supervisor turns into
    // QS_ICON_THEME, so it takes a restart of the shell (the supervisor starts it again) and never touches kdeglobals.
    readonly property var shellIconChoices: [{ value: "@kde", label: "Follow the desktop (KDE)" }].concat(iconThemes)
    property string iconStatus: ""
    // the session starts the shell again when it quits (scripts/session.sh)
    readonly property bool supervised: (Quickshell.env("ZORIA_SUPERVISED") || (Quickshell.env("ZORIA_TEST") ? "" : Quickshell.env("REVISH_SUPERVISED") || Quickshell.env("ZAIAC_SUPERVISED"))) === "1"
    function chooseShellIcons(value) {
        set(schema.find(i => i.target === "config" && i.key === "shellIconTheme"), value === "@kde" ? "" : value)
    }
    Process {
        id: shellIconSet
        property string wanted: ""
        onExited: code => {
            if (code !== 0) { root.iconStatus = "that icon theme is not installed"; return }
            Config.iconRevision++
            root.refreshMonochrome()
            if (root.supervised) { root.iconStatus = "restarting the shell"; shellRestart.pending = true }
            else root.iconStatus = "restart the shell to apply " + (wanted === "" ? "the desktop theme" : wanted)
        }
    }
    // The message bus was started afresh under the running shell: its players, notifications and tray are on the dead one,
    // and only a new process gets a new connection (tools/helper/bus.cpp). A reload does not.
    Process {
        running: root.supervised
        command: [Quickshell.shellPath("bin/zoria-helper"), "bus-watch"]
        stdout: SplitParser {
            onRead: line => { if (line.trim() === "again") { console.log("the message bus was started again: so is the shell"); shellRestart.pending = true } }
        }
    }
    // A restart must not take down the window holding the session lock, nor cut a recording short.
    Timer {
        id: shellRestart
        property bool pending: false
        interval: 400
        running: pending && !ShellLock.locked && !Rec.active
        onTriggered: {
            pending = false
            file.waitForJob()
            Qt.quit()
        }
    }
    Process {
        id: shellMono
        stdout: StdioCollector { onStreamFinished: Config.iconThemeMonochrome = text.trim() === "true" }
    }
    // Which recolouring applies follows the theme the shell really uses: its own when one is chosen, else the desktop's.
    function refreshMonochrome() {
        if (Config.shellIconTheme !== "") {
            shellMono.command = [Quickshell.shellPath("bin/zoria-helper"), "mono-theme", Config.shellIconTheme]
            shellMono.running = true
        } else if (kde.iconMonochrome === "true") Config.iconThemeMonochrome = true
        else {
            // none chosen here or in the session: the helper says what the theme it falls back on is (it may be one
            // of the monochrome sets ZORIA installs, which must be drawn in the surface's ink)
            shellMono.command = [Quickshell.shellPath("bin/zoria-helper"), "mono-theme", ""]
            shellMono.running = true
        }
    }
    function refreshFonts() { if (!fonts.running) fonts.running = true }
    property var fontFamilies: ["Iosevka Nerd Font", "monospace"]
    function id(item) { return item.target + "." + item.key }
    function runtimeValue(item, v) {
        return item.type === "font" ? SettingsFile.face(v, Qt.fontFamilies()) : v
    }
    function get(item) {
        if (item.type === "font" && values[id(item)] !== undefined) return values[id(item)]
        if (item.target === "system") return SystemSettings.values[item.key]
        if (item.target === "kde") return kde[item.key] !== undefined ? kde[item.key] : ""
        return object(item.target)[propName(item)]
    }
    function changed(item) { return values.hasOwnProperty(id(item)) }
    readonly property int changedCount: Object.keys(values).length

    function coerce(item, v) {
        // Old settings and shipped presets use a boolean.
        if (item.key === "panelTaskLabels") return v === true ? "icons + names" : item.options.includes(v) ? v : "icons"
        if (item.type === "list" || item.type === "modules") {
            if (Array.isArray(v)) return v.slice()
            return String(v).split(",").map(x => x.trim()).filter(x => x !== "")
        }
        if (item.target === "kde") return String(v)
        if ((item.type === "int" || item.type === "real") && !isFinite(Number(v))) return defaults.hasOwnProperty(id(item)) ? defaults[id(item)] : 0      // no number
        if (item.type === "int") return Math.round(Number(v))
        if (item.type === "real") return Number(v)
        if (item.type === "bool") return !!v
        // snapshots saved before colours were kept as text hold the QColor's fields ({r, g, b, a, ...}); read them back
        if (item.type === "color" && v !== null && typeof v === "object" && typeof v.r === "number")
            return Qt.rgba(v.r, v.g, v.b, typeof v.a === "number" ? v.a : 1).toString()
        return v                       // string / color / enum
    }

    // one config knob by its key, for code that is not a settings row (the first-run welcome)
    function setConfig(key, v) {
        const item = schema.find(i => i.target === "config" && i.key === key)
        if (item) set(item, v)
    }
    // Also cover changes from the type slot, scale slider and settings reload.
    readonly property string applicationFonts: JSON.stringify({
        "theme.font": Theme.font, "theme.terminalFont": Theme.terminalFont,
        "theme.fontNormal": Theme.baseFontNormal, "theme.fontSmall": Theme.baseFontSmall,
        scale: Theme.uiScale
    })
    function syncApplicationFonts() {
        if (loaded && !safe && !settingsError && (Compositor.hyprland || Compositor.wayfire) && Panels.hostKey === "")
            appPresetTimer.restart()
    }
    onApplicationFontsChanged: syncApplicationFonts()
    onLoadedChanged: syncApplicationFonts()
    function updateAppPresets(item) {
        if (loaded && !remote && (Compositor.hyprland || Compositor.wayfire) && (item.key === "qtPreset" || item.key === "gtkPreset"))
            appPresetTimer.restart()
    }
    Timer {
        id: appPresetTimer
        interval: 100
        onTriggered: Quickshell.execDetached([Quickshell.shellPath("bin/zoria-helper"), "apply", "app-presets",
            Config.qtPreset === "Follow desktop" ? "" : Config.qtPreset,
            Config.gtkPreset === "Follow desktop" ? "" : Config.gtkPreset, root.applicationFonts])
    }
    function set(item, v) {
        v = coerce(item, v)
        if (remote) {
            // shown here at once; set, written and acted on by the shell
            send(item, v)
            if (item.target === "system" || item.target === "kde") return
            object(item.target)[propName(item)] = runtimeValue(item, v)
            const o = Object.assign({}, values)
            o[id(item)] = item.type === "color" ? String(v) : v
            values = o
            return
        }
        if (item.target === "system") { SystemSettings.set(item.key, v); return }
        if (item.target === "kde") {
            const k = Object.assign({}, kde)
            k[item.key] = v
            kde = k
            kdeQueue.push([item.key, String(v)])
            kdeNext()
            return
        }
        // Apply the layout once on explicit selection. Subsequent edits and
        // preset restores must keep the user's module list and edge choices.
        if (!bulk && item.target === "config" && item.key === "barStyle" && v === "attache") {
            setConfig("desktopLayout", "panel")
            setConfig("barPosition", "bottom")
            setConfig("barHeight", 38)
            setConfig("barMargin", 0)
            setConfig("barIslands", false)
            setConfig("launcherDot", true)
            setConfig("statusLeds", true)
        }
        object(item.target)[propName(item)] = runtimeValue(item, v)
        const o = Object.assign({}, values)
        o[id(item)] = item.type === "color" ? String(v) : v
        values = o
        save()
        updateAppPresets(item)
        if (item.target === "config" && item.key === "frameVariant" && !bulk) applyFrameVariant(v)
        if (item.target === "config" && item.key === "shellIconTheme" && loaded) {
            shellIconSet.wanted = v
            shellIconSet.command = [Quickshell.shellPath("bin/zoria-helper"), "shell-icons"].concat(v === "" ? ["clear"] : ["set", v])
            shellIconSet.running = true
        }
        if (item.target === "config" && (item.key === "frameFrom" || item.key === "toolkitFrom") && loaded)
            Quickshell.execDetached([Quickshell.shellPath("bin/zoria-helper"), "apply", "source", item.key === "frameFrom" ? "frame" : "toolkit", String(v)])
        if (item.target === "config" && item.key === "appearance" && loaded && !bulk) applyAppearance(v)
        if (item.target === "config" && item.key === "presetIcons" && loaded && !bulk) applyPresetIcons(v)
        if (item.target === "config" && (["switcherStyle", "frameScale", "ringButton"].indexOf(item.key) >= 0 || item.only) && loaded) {
            if (item.key !== "switcherStyle" && !item.only && Compositor.labwc)
                Quickshell.execDetached([Quickshell.shellPath("bin/zoria-helper"), "labwc", "set", item.key, String(v)])
            else
                Quickshell.execDetached([Quickshell.shellPath("bin/zoria-helper"), "apply", "option", item.key, String(v)])
        }
        if (item.target === "config" && item.key === "themeToZed" && loaded)
            Quickshell.execDetached([Quickshell.shellPath("bin/zoria-helper"), "apply", "option", "themeZed", String(v)])
    }
    // ================================================================ parts (PRESETS 0.15)
    // A preset is eight slots. Choosing a preset sets all of them; choosing a source for one slot changes only that slot.
    readonly property var slots: [
        { id: "structure", label: "Structure", help: "surfaces, bar, dock, launcher, notices, control layout" },
        { id: "palette", label: "Palette", help: "colour roles and how see-through the surfaces are" },
        { id: "type", label: "Type", help: "font families and sizes" },
        { id: "motion", label: "Motion", help: "motion style and durations" },
        { id: "ambience", label: "Ambience", help: "texture, glow, scanlines, grain, atmosphere" },
        { id: "frame", label: "Native frame", help: "borders, radius, shadow, window frames and cursor, in the shell and the compositor" },
        { id: "toolkit", label: "Toolkit and icons", help: "GTK and Qt scheme, terminal, fetch, icon style, lock screen" },
        { id: "language", label: "Language", help: "workspace names" }
    ]
    readonly property var slotKeys: ({
        palette: ["theme.bg", "theme.desktop", "theme.bgAlt", "theme.bgRaised", "theme.scrim", "theme.fg", "theme.fgDim", "theme.fgFaint", "theme.line", "theme.lineDim",
                  "theme.accent", "theme.onAccent", "theme.critical", "theme.amber", "theme.liveColor", "theme.panel",
                  "theme.surface", "theme.bevelLight", "theme.bevelDark", "theme.opacityBar", "theme.opacityDock", "theme.opacityPanel",
                  "theme.opacityOverlay", "theme.bracketInk", "theme.meterFill", "config.glowColor", "config.auroraA", "config.auroraB", "config.liveGreen"],
        type: ["theme.font", "theme.fontDisplay", "theme.terminalFont", "theme.fontSmall", "theme.fontNormal", "theme.fontLarge", "theme.fontClock"],
        motion: ["theme.anim", "config.motionStyle", "config.reducedMotion", "config.dockBounce", "config.dockMagnify"],
        ambience: ["config.crtEffects", "config.scanlineOpacity", "config.grainOpacity", "config.typewriter", "config.typewriterSpeed", "config.idleFadeSeconds",
                   "config.glow",
                   "config.glitch", "config.auroraOn", "config.auroraSpeed", "config.visualizer", "config.visualizerStyle", "config.visualizerDesktop",
                   "config.frost"],
        frame: ["theme.radius", "theme.shadow", "theme.shadowColor", "theme.shadowBlur", "theme.shadowDy", "theme.border", "theme.gap", "theme.pad",
                "theme.brackets", "theme.bracket", "theme.bracketThickness", "config.borderGradient",
                "config.flatBorders", "config.tonal", "config.bevelDepth", "config.borderDash", "config.frameFrom"],
        toolkit: ["config.iconStyle", "config.terminalPalette", "config.fastfetchProfile", "config.toolkitFrom"],
        language: ["config.workspaceNames"]
    })
    readonly property var slotByKey: {
        const m = {}
        for (const slot in slotKeys) for (const k of slotKeys[slot]) m[k] = slot
        return m
    }
    function slotOf(item) { return slotByKey[id(item)] || "structure" }
    // the knobs a preset can set at all, and the schema items of one slot among them
    readonly property var presetKeys: {
        const m = {}
        for (const p of builtinPresets) for (const k in p.values) m[k] = true
        return m
    }
    // knobs that recolour other knobs when set (appearance) are not part of a slot: the colours themselves are
    readonly property var slotSkip: ["config.appearance"]
    function slotItems(slot) {
        return schema.filter(i => (i.target === "theme" || i.target === "config") && !i.noPreset && !i.editorOnly && slotSkip.indexOf(id(i)) < 0
            && slotOf(i) === slot && (presetKeys[id(i)] === true || slotKeys[slot] && slotKeys[slot].indexOf(id(i)) >= 0))
    }
    // Public names that changed (third-party marks out, PRESETS D17b); a saved name still finds its preset.
    readonly property var formerPresetNames: ({ "SKY GLASS": "CIRRUS", "LOOKING GLASS": "WONDERLAND", "FRUTIGER": "CIRRUS", "AERO": "CIRRUS", "NEXTSTEP": "SLAB WORKSPACE", "BLACK/RED BSD": "BLACK/RED",
        "MAXIMALIST": "GHOST" })
    function presetByName(name) {
        const now = formerPresetNames[name] || name
        return builtinPresets.find(p => p.name === now) || customPresets.find(p => p.name === name) || null
    }
    // what a preset says for one knob: its own value, else the shipped default
    function valueFor(preset, item) {
        const key = id(item)
        const value = preset && preset.values && preset.values.hasOwnProperty(key) ? preset.values[key] : defaults[key]
        return item.key === "panelTaskLabels" ? coerce(item, value) : value
    }
    function same(a, b) {
        if (Array.isArray(a) || Array.isArray(b)) return JSON.stringify(a) === JSON.stringify(b)
        const x = String(a).toLowerCase(), y = String(b).toLowerCase()
        if (x === y) return true
        const nx = Number(x), ny = Number(y)
        return x !== "" && y !== "" && isFinite(nx) && isFinite(ny) && Math.abs(nx - ny) < 1e-9
    }
    function slotMatches(slot, preset) {
        if (slot === "frame" && Config.frameFrom !== "" && Config.frameFrom !== preset.name) return false
        if (slot === "toolkit" && Config.toolkitFrom !== "" && Config.toolkitFrom !== preset.name) return false
        for (const item of slotItems(slot)) {
            const key = id(item)
            if (key === "config.frameFrom" || key === "config.toolkitFrom") continue
            if (!same(get(item), valueFor(preset, item))) return false
        }
        return true
    }
    // the name of the first built-in preset whose values the slot currently equals, or "custom"
    function slotSource(slot) {
        values   // recompute when a value changes
        if (!captured) return ""
        const here = presetByName(Config.presetName)           // the applied preset wins a tie: many presets share a default
        if (here && slotMatches(slot, here)) return here.name
        for (const p of builtinPresets) if (slotMatches(slot, p)) return p.name
        return "custom"
    }
    function applySlot(slot, presetName) {
        if (forward("applySlot", arguments)) return true
        const preset = presetByName(presetName)
        if (!preset) return
        presetHistory = [fullState()].concat(presetHistory).slice(0, 10)
        bulk = true
        try {
            for (const item of slotItems(slot)) {
                const key = id(item)
                if (key === "config.frameFrom" || key === "config.toolkitFrom") continue
                set(item, valueFor(preset, item))
            }
        } finally {
            bulk = false
        }
        if (slot === "frame") set(schema.find(i => i.target === "config" && i.key === "frameFrom"), preset.name === Config.presetName ? "" : preset.name)
        if (slot === "toolkit") set(schema.find(i => i.target === "config" && i.key === "toolkitFrom"), preset.name === Config.presetName ? "" : preset.name)
        presetStatus = (slotLabel(slot)) + " now from " + preset.name
        savePresetData()
    }
    function slotLabel(slot) { const s = slots.find(x => x.id === slot); return s ? s.label : slot }
    // every knob whose value differs from what the applied preset says (PRESETS 0.15: "My changes")
    function overrides() {
        values
        if (!captured) return []
        const preset = presetByName(Config.presetName)
        if (!preset) return []
        const out = []
        for (const item of schema) {
            if ((item.target !== "theme" && item.target !== "config") || item.noPreset || item.editorOnly) continue
            const key = id(item)
            if (!(presetKeys[key] === true || changed(item))) continue
            const base = valueFor(preset, item)
            if (base === undefined || same(get(item), base)) continue
            out.push({ id: key, item: item, label: item.label, group: item.group, slot: slotOf(item), now: get(item), base: base })
        }
        return out
    }
    function resetOverride(entry) {
        if (forward("resetOverride", arguments)) return true
        const preset = presetByName(Config.presetName)
        if (preset) set(entry.item, valueFor(preset, entry.item))
    }
    function resetAllOverrides() {
        if (forward("resetAllOverrides", arguments)) return true
        const preset = presetByName(Config.presetName)
        if (!preset) return
        presetMemory = PresetMemory.remember(presetMemory, preset.name, [])
        presetHistory = [Object.assign(fullState(), { "config.presetName": preset.name })].concat(presetHistory).slice(0, 10)
        const list = overrides()
        bulk = true
        try { for (const e of list) set(e.item, valueFor(preset, e.item)) } finally { bulk = false }
        presetStatus = "back to the values of " + preset.name
        savePresetData()
    }
    // The settings window's "changed" mark and its reset: a knob differs when it is not what the applied preset says
    // (or, with no preset applied or for a knob no preset sets, when it is not the shipped default). KDE, system and
    // knobs that belong to other programs are never marked.
    function differs(item) {
        values
        if (item.target !== "theme" && item.target !== "config") return false
        const preset = item.noPreset ? null : presetByName(Config.presetName)
        if (!preset) return changed(item)
        if (!captured) return false
        const base = valueFor(preset, item)
        return base !== undefined && !same(get(item), base)
    }
    // A settings file from before the shell remembered which preset was applied has no config.presetName, and the
    // settings window would then compare everything with the shipped defaults. When the values plainly are one preset
    // (three quarters of its knobs equal, and far more than for any other), that preset is named.
    // taken out: OCCULT and NOIR (PRESETS D24), and the whole PROGMAN family with the old looks kept as its variants (the user,
    // 2026-12-09; HALCYON is to stand in its place). Their users start again from STANDARD.
    readonly property var removedPresets: ["OCCULT", "NOIR", "PROGMAN", "ARCHIVE", "DRAFTING", "DRAWERS", "MAINFRAME GREEN", "VGA BLUE",
                                           "WINDOWS 3.1", "AMIGA WORKBENCH", "COBALT BENCH", "IBM 3270", "MS-DOS"]
    // The former sub-presets (PRESETS D33): no longer offered (their values are kept in presets/variants). A session on
    // one keeps every setting it has; only the name it shows becomes its family's.
    readonly property var foldedPresets: ({ "GRAPHITE FLOW": "STANDARD", "MIDNIGHT": "STANDARD", "POLAR LIGHT": "PORCELAIN",
        "AURORA GLASS": "CIRRUS",
        "NET DIVE": "GHOST", "CHROME CITY": "GHOST", "NEON NOIR": "GHOST", "BLACKOUT": "GHOST",
        "TERMINAL": "GHOST", "BLACK/RED": "SLAB WORKSPACE", "RIO": "SLAB WORKSPACE" })
    function inferPreset() {
        if (removedPresets.indexOf(Config.presetName) >= 0 && !customPresets.some(p => p.name === Config.presetName)) {
            const standard = builtinPresets.find(p => p.name === "STANDARD")
            if (standard) applyPreset(standard)
            return
        }
        const former = formerPresetNames[Config.presetName] || Config.presetName
        const renamed = foldedPresets[former] || formerPresetNames[Config.presetName]
        if (renamed && !customPresets.some(p => p.name === Config.presetName)) {
            const named = schema.find(i => i.target === "config" && i.key === "presetName")
            if (named) set(named, renamed)
            return
        }
        if (Config.presetName !== "" || Object.keys(values).length === 0 || builtinPresets.length < 2) return
        // only what a settings file can hold counts: a preset's own extras (its picture) are never in `values`, and counted
        // as differences they hid a preset from its nearest sub-preset (PORCELAIN from LICHEN, by one key)
        const known = {}
        for (const item of schema) known[id(item)] = true
        const scores = builtinPresets.map(p => {
            const keys = Object.keys(p.values).filter(k => known[k])
            const equal = keys.filter(k => values.hasOwnProperty(k) && same(values[k], p.values[k])).length
            return { name: p.name, score: keys.length ? equal / keys.length : 0 }
        }).sort((a, b) => b.score - a.score)
        // the best match by a clear head: three quarters of its knobs, and more of them than any other preset has. A
        // family's sub-presets differ from their head in a handful of colours only, so "far more than any other" (a
        // fifth of the knobs) never held between them; one whole knob more is what tells them apart.
        const knob = 1 / Math.max(1, Object.keys(known).length)
        if (scores[0].score < 0.75 || scores[0].score - scores[1].score < knob) return
        const item = schema.find(i => i.target === "config" && i.key === "presetName")
        if (item) set(item, scores[0].name)
    }
    function restore(item) {
        const preset = item.noPreset ? null : presetByName(Config.presetName)
        if (preset) set(item, valueFor(preset, item))
        else reset(item)
    }
    // every differing knob of one settings page at once; "revert" undoes it like a preset
    // `keys`: the settings of a page that gathers them from several groups (settingsPages.js); without it a whole group
    function restoreGroup(group, keys) {
        if (forward("restoreGroup", arguments)) return true
        const list = schema.filter(i => (keys ? keys.indexOf(i.key) >= 0 : i.group === group) && !i.editorOnly && shown(i) && differs(i))
        if (!list.length) return
        presetHistory = [fullState()].concat(presetHistory).slice(0, 10)
        bulk = true
        try { for (const i of list) restore(i) } finally { bulk = false }
        presetStatus = list.length + " settings back to " + (Config.presetName || "the defaults")
        savePresetData()
    }
    // export and import of the overrides as one JSON file in the home folder (the same file is the share format)
    readonly property string exportPath: (Quickshell.env("HOME") || "") + "/zoria-my-changes.json"
    property string changesStatus: ""
    function exportChanges() {
        const o = {}
        for (const e of overrides()) o[e.id] = e.now
        const doc = JSON.stringify({ format: "zoria-changes", base: Config.presetName, changes: o }, null, 2) + "\n"
        exportFile.setText(doc)
        changesStatus = "wrote " + Object.keys(o).length + " changes to " + exportPath
    }
    function importChanges() {
        if (forward("importChanges", arguments)) return true
        let doc = null
        try { doc = JSON.parse(exportFile.text()) } catch (e) {}
        if (!doc || doc.format !== "zoria-changes" || !doc.changes) { changesStatus = "no valid file at " + exportPath; return }
        presetHistory = [fullState()].concat(presetHistory).slice(0, 10)
        let n = 0
        const byId = {}
        for (const item of schema) byId[id(item)] = item
        bulk = true
        try { for (const k in doc.changes) if (byId[k] && !byId[k].noPreset) { set(byId[k], doc.changes[k]); ++n } } finally { bulk = false }
        changesStatus = "applied " + n + " changes from " + exportPath
        savePresetData()
    }
    FileView { id: exportFile; path: root.exportPath; printErrors: false }

    // PORCELAIN's light and dark appearances (PRESETS 7.5). `auto` follows the platform colour scheme. Every colour stays editable.
    readonly property var appearances: ({
        light: { bg: "#edeff4", panel: "#ffffff", surface: "#ffffff", bgAlt: "#f2f2f7", bgRaised: "#ffffff", fg: "#1d1d1f", fgDim: "#6e6e73", fgFaint: "#a1a1a6",
                 line: "#d1d1d6", lineDim: "#e5e5ea", accent: "#0070f0", onAccent: "#ffffff", critical: "#ff3b30", amber: "#ff9500", shadowColor: "#38000000",
                 scrim: "#40202225", terminal: "shell" },
        dark: { bg: "#1c1c1e", panel: "#2c2c2e", surface: "#2c2c2e", bgAlt: "#3a3a3c", bgRaised: "#3a3a3c", fg: "#f5f5f7", fgDim: "#a1a1a6", fgFaint: "#6e6e73",
                line: "#48484a", lineDim: "#38383a", accent: "#0a84ff", onAccent: "#ffffff", critical: "#ff453a", amber: "#ff9f0a", shadowColor: "#66000000",
                scrim: "#80000000", terminal: "shell" }
    })
    readonly property bool platformDark: Qt.styleHints.colorScheme === Qt.Dark
    function applyAppearance(name) {
        if (forward("applyAppearance", arguments)) return true
        const resolved = name === "auto" ? (platformDark ? "dark" : "light") : name
        const p = appearances[resolved]
        if (!p) return
        for (const k of ["bg", "panel", "surface", "bgAlt", "bgRaised", "fg", "fgDim", "fgFaint", "line", "lineDim", "accent", "onAccent", "critical", "amber", "shadowColor", "scrim"])
            set(schema.find(i => i.target === "theme" && i.key === k), p[k])
        set(schema.find(i => i.target === "config" && i.key === "terminalPalette"), p.terminal)
        Quickshell.execDetached([Quickshell.shellPath("bin/zoria-helper"), "apply", "appearance", resolved])
        Themes.pushSoon()
    }
    Connections { target: Qt.styleHints; function onColorSchemeChanged() { if (Config.appearance === "auto" && root.loaded) root.applyAppearance("auto") } }
    // A frame colour variant changes the glass tint and the glow only (PRESETS 5.5). Both stay editable afterwards.
    property var frameVariants: []
    function applyFrameVariant(name) {
        const v = frameVariants.find(x => x.name === name)
        if (!v) return
        set(schema.find(i => i.target === "config" && i.key === "glassTint"), v.tint)
        set(schema.find(i => i.target === "config" && i.key === "aeroGlowTint"), v.glow)
        Quickshell.execDetached([Quickshell.shellPath("bin/zoria-helper"), "apply", "variant", name])
    }
    FileView {
        path: Quickshell.shellPath("assets/frame-variants.json")
        printErrors: false
        onLoaded: { try { root.frameVariants = JSON.parse(text()).variants || [] } catch (e) {} }
    }

    function modulesFor(item) { return item && item.key === "quickToggles" ? quickModules : barModules }
    function quickToggleItem() { return schema.find(i => i.key === "quickToggles") }
    function hasModule(item, key) { return ((item && Config[item.key]) || []).indexOf(key) >= 0 }
    // One entry on or off in an ordered module list.
    function toggleModule(item, key, force) {
        if (!item) return
        const cur = (Config[item.key] || []).slice()
        const i = cur.indexOf(key)
        const want = force === undefined ? i < 0 : !!force
        if (!want && i >= 0) cur.splice(i, 1)
        else if (want && i < 0) {
            cur.push(key)
            const order = modulesFor(item).map(m => m.key)
            cur.sort((a, b) => order.indexOf(a) - order.indexOf(b))
        }
        set(item, cur)
    }
    function moveModule(item, key, delta) {
        if (!item) return
        const cur = (Config[item.key] || []).slice()
        const from = cur.indexOf(key)
        const to = Math.max(0, Math.min(cur.length - 1, from + delta))
        if (from < 0 || from === to) return
        const picked = cur.splice(from, 1)[0]
        cur.splice(to, 0, picked)
        set(item, cur)
    }
    function quickCommand(arg) {
        const words = String(arg || "").trim().toLowerCase().split(/\s+/).filter(x => x !== "")
        const verb = words[0] || "list"
        const key = words[1] || ""
        if (verb === "list") {
            Quickshell.execDetached(["notify-send", "CONTROL quick toggles", QuickToggles.visibleIds.join(" · ")])
            return
        }
        const toggle = QuickToggles.get(key)
        if (!toggle) {
            Quickshell.execDetached(["notify-send", "Unknown quick toggle", key || "use: quick hide|show|toggle NAME"])
            return
        }
        const want = verb === "show" ? true : verb === "hide" ? false : toggle.shown === false
        if ((toggle.shown !== false) !== want) QuickToggles.toggle(key)
    }

    function reset(item) {
        if (item.target === "system" || item.target === "kde") return   // not ours to reset
        if (remote) send(item, undefined)
        const key = id(item)
        if (defaults.hasOwnProperty(key)) object(item.target)[propName(item)] = defaults[key]
        const o = Object.assign({}, values)
        delete o[key]
        values = o
        save()
        updateAppPresets(item)
    }
    function resetAll() {
        if (forward("resetAll", arguments)) return true
        if (!captured) captureDefaults()
        for (const item of schema) {
            if (item.target === "system" || item.target === "kde" || item.key === "enabledPlugins" || item.noPreset) continue
            if (defaults.hasOwnProperty(id(item))) object(item.target)[propName(item)] = defaults[id(item)]
        }
        // what a preset never touches (noPreset: your picture, the Hyprland layout, Zed) stays in the file too;
        // dropping it here lost it at the reload that follows every preset
        const kept = {}
        for (const item of schema) if (item.noPreset && values.hasOwnProperty(id(item))) kept[id(item)] = values[id(item)]
        if (Config.enabledPlugins.length) kept["config.enabledPlugins"] = Config.enabledPlugins.slice()
        values = kept
        save()
    }

    // Values that went with the looks that used them (PRESETS D48; the style code on 2026-12-10). A settings file, a custom
    // preset or a kept state that still holds one loses that key, so the key falls back to its default.
    readonly property var retiredValues: ({
        "config.iconStyle": ["pixel"],
        "config.surfaceStyle": ["cell"],
        "config.barStyle": ["oia", "menubar"],
        "config.dockStyle": ["tiles", "fkeys", "iconrow"],
        "config.launcherStyle": ["program-manager", "workbench", "menu-numbered", "run"],
        "config.notificationStyle": ["workbench"],
        "config.terminalPalette": ["phosphor-green", "phosphor-amber", "phosphor-white", "aero", "tahoe", "tahoe-light", "nextstep", "aero-orb", "standard", "maximalist"]
    })
    // Values that were renamed or folded into another (ROADMAP 73, 2026-12-10: the launchers; their old names were other
    // products' names). An old settings file, custom preset or kept state is read as if it had said the new thing;
    // "also" are the keys the old value implied.
    readonly property var renamedValues: ({
        "config.launcherStyle": {
            "plasma": { to: "menu" }, "plasma-fullscreen": { to: "grid" }, "win7": { to: "two-pane" }, "nextstep": { to: "columns" },
            "compact": { to: "palette", also: { "config.launcherAnchored": true } },
            "command-center": { to: "deck" }, "atelier": { to: "deck", also: { "config.launcherDeckTiles": true } }
        }
    })
    readonly property var goneKeys: ["config.columnBrowser"]          // knobs that no longer exist (the column browser is a style)
    function withoutRetired(v) {
        const out = {}
        for (const k in v) {
            if (goneKeys.indexOf(k) >= 0) continue
            if (retiredValues[k] && retiredValues[k].indexOf(v[k]) >= 0) continue
            const r = renamedValues[k] && renamedValues[k][v[k]]
            if (r) { out[k] = r.to; for (const a in (r.also || {})) if (v[a] === undefined) out[a] = r.also[a] }
            else out[k] = v[k]
        }
        return out
    }
    function captureDefaults() {
        const d = {}
        for (const item of schema) {
            if (item.target === "system" || item.target === "kde") continue
            d[id(item)] = get(item)
        }
        defaults = d
        captured = true
    }
    function apply() {
        for (const item of schema) {
            if (item.target === "system" || item.target === "kde") continue
            const key = id(item)
            if (values.hasOwnProperty(key)) object(item.target)[propName(item)] = runtimeValue(item, coerce(item, values[key]))
        }
    }
    function save() {
        if (remote) return
        if (loaded && !settingsError) {
            const text = SettingsFile.encode(values)
            written = written.concat([text]).slice(-8)
            file.setText(text)
        }
    }

    // defaults must be read before anything is applied on top of them — if the settings file
    // wins the race, MAXIMALIST (and RESET) would "restore" whatever was already loaded
    Component.onCompleted: captureDefaults()

    // ------------------------------------------------------------------ palette import
    property string paletteStatus: ""
    signal paletteImported(string kind, string source, int count)
    signal paletteImportFailed(string message)
    // path: only for "wallpaper", when the caller knows which picture it means — Plasma
    // writes its own config lazily, so asking it right after a change returns the old one
    function importPalette(kind, path) {
        if (forward("importPalette", arguments)) return true
        paletteStatus = "reading…"
        const cmd = (kind === "wallpaper" && Config.wallpaperThemeOpposite ? ["env", "ZORIA_PALETTE_SIDE=opposite"] : []).concat([Quickshell.shellPath("bin/zoria-helper"), "palette",
                     kind === "wallpaper" ? "--wallpaper" : kind === "scheme" ? "--scheme" : "--kde"])
        if ((kind === "wallpaper" || kind === "scheme") && path) cmd.push(String(path))
        paletteProc.running = false
        paletteProc.kind = kind
        paletteProc.command = cmd
        paletteProc.running = true
    }
    Process {
        id: paletteProc
        property string kind: ""
        stdout: StdioCollector {
            onStreamFinished: {
                let o = null
                try {
                    o = JSON.parse(text)
                } catch (e) {
                    root.paletteStatus = "could not read the palette"
                    root.paletteImportFailed(root.paletteStatus)
                    return
                }
                if (o.error) {
                    root.paletteStatus = o.error
                    root.paletteImportFailed(root.paletteStatus)
                    return
                }
                const byId = {}
                for (const item of root.schema) byId[root.id(item)] = item
                let n = 0
                for (const key in o) {
                    if (key.charAt(0) === "_") continue
                    if (byId[key]) { root.set(byId[key], o[key]); n++ }
                }
                root.paletteStatus = n + " colours from " + (o._source || "?")
                root.paletteImported(paletteProc.kind, o._source || "?", n)
            }
        }
        stderr: StdioCollector {
            onStreamFinished: if (text.trim() !== "") {
                root.paletteStatus = text.trim().split("\n").pop()
                root.paletteImportFailed(root.paletteStatus)
            }
        }
    }

    // ------------------------------------------------------------------ KDE input settings
    readonly property string kdeScript: Quickshell.shellPath("scripts/kde-input.sh")
    property var kdeQueue: []
    function kdeNext() {
        if (kdeSet.running || kdeQueue.length === 0) return
        const job = kdeQueue.shift()
        kdeSet.settingKey = job[0]
        kdeSet.command = ["sh", kdeScript, "set", job[0], job[1]]
        kdeSet.running = true
    }
    Process {
        id: kdeSet
        property string settingKey: ""
        onExited: {
            if (settingKey === "iconTheme") {
                Config.iconRevision++
                iconReload.restart()
            }
            root.kdeNext()
        }
    }
    // Qt caches the platform icon theme for the lifetime of the process. A normal binding
    // refresh updates paths but not QIcon::themeName, so finish the change with a hot reload.
    Timer { id: iconReload; interval: 120; onTriggered: ShellLock.reload(true) }
    Process {
        id: kdeGet
        running: true
        command: ["sh", Quickshell.shellPath("scripts/kde-input.sh"), "get"]
        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    root.kde = JSON.parse(text) || ({})
                    root.refreshMonochrome()
                } catch (e) {}
            }
        }
    }
    Process {
        id: kdeThemes
        running: true
        command: ["sh", Quickshell.shellPath("scripts/kde-input.sh"), "themes"]
        stdout: StdioCollector {
            onStreamFinished: {
                const list = text.split("\n").map(x => x.trim()).filter(x => x !== "")
                if (list.length > 0) root.cursorThemes = list
            }
        }
    }
    Process {
        id: kdeIcons
        running: true
        command: ["sh", Quickshell.shellPath("scripts/kde-input.sh"), "icons"]
        stdout: StdioCollector {
            onStreamFinished: {
                const list = text.split("\n").map(x => {
                    const p = x.trim().split("|")
                    return { value: p.shift() || "", label: p.join("|") || p[0] || "" }
                }).filter(x => x.value !== "")
                if (list.length > 0) root.iconThemes = list
            }
        }
    }
    Process {
        id: fonts
        running: true
        command: ["sh", "-c", "fc-list : family 2>/dev/null | cut -d: -f2- | tr , '\\n' | sed 's/^[[:space:]]*//' | sed '/^$/d' | sort -fu"]
        stdout: StdioCollector {
            onStreamFinished: {
                const list = text.split("\n").map(x => x.trim()).filter(x => x !== "")
                if (list.length > 0) root.fontFamilies = list
                if (root.loaded) for (const item of root.schema)
                    if (item.type === "font" && root.changed(item))
                        root.object(item.target)[root.propName(item)] = root.runtimeValue(item, root.get(item))
            }
        }
    }


    // ------------------------------------------------------------------ safe mode (ROADMAP 35)
    // The session's supervisor starts the shell with ZORIA_SAFE=1 after it died right after starting twice in a row
    // (scripts/session-common.sh). The settings and the colour pack are then put aside, not read: the shell comes up on
    // its built-in defaults and says so (modules/help/SafeNotice.qml). Nothing is deleted: RESTORE puts them back and
    // reloads, and the files stay beside the settings as *.broken-<time>.json either way.
    readonly property string runtimeDir: Quickshell.env("XDG_RUNTIME_DIR") || "/tmp"
    readonly property bool safe: (Quickshell.env("ZORIA_SAFE") || (Quickshell.env("ZORIA_TEST") ? "" : Quickshell.env("REVISH_SAFE") || Quickshell.env("ZAIAC_SAFE"))) === "1" && safeOff.text().trim() !== "off"
    property bool safeHandled: false
    property string safeAside: ""              // where the settings were put, "" when there were none
    property bool safeNotice: false            // the notice is showing
    FileView { id: safeOff; path: root.runtimeDir + "/zoria-safe-off"; blockLoading: true; printErrors: false }
    Process {
        id: setAside
        property string stamp: ""
        command: ["sh", "-c", 'd=${1%/}; s=$2; for f in settings theme; do [ -f "$d/$f.json" ] && mv "$d/$f.json" "$d/$f.broken-$s.json"; done; [ -f "$d/settings.broken-$s.json" ] && echo "$d/settings.broken-$s.json"',
                  "sh", Quickshell.statePath(""), stamp]
        stdout: StdioCollector { onStreamFinished: root.safeAside = text.trim() }
        onExited: {
            if (!root.captured) root.captureDefaults()
            root.values = ({})
            root.safeNotice = true
            root.loaded = true
            console.warn("safe mode: the shell stopped right after starting twice; the settings were put aside" + (root.safeAside !== "" ? " at " + root.safeAside : ""))
        }
    }
    function safeStart() {
        safeHandled = true
        setAside.stamp = Qt.formatDateTime(new Date(), "yyyyMMdd-HHmmss")
        setAside.running = true
    }
    function safeRestore() {                    // put them back and try again: safe mode is off for this session
        if (safeAside === "") { safeNotice = false; return }
        restore.running = true
    }
    function safeKeep() { safeNotice = false }  // go on with the defaults; the files stay aside
    Process {
        id: restore
        command: ["sh", "-c", 'a=$1; d=$(dirname "$a"); s=${a##*.broken-}; s=${s%.json}; echo off > "$2"; mv -f "$a" "$d/settings.json"; [ -f "$d/theme.broken-$s.json" ] && mv -f "$d/theme.broken-$s.json" "$d/theme.json"; true',
                  "sh", root.safeAside, root.runtimeDir + "/zoria-safe-off"]
        onExited: ShellLock.reload(true)
    }

    FileView {
        id: file
        path: root.statePathOf("settings.json")
        printErrors: false
        watchChanges: true
        onFileChanged: reload()
        onLoaded: {
            if (root.loaded) { root.merge(file.text()); return }       // a change from outside, after the start
            if (root.safe && !root.safeHandled) { root.safeStart(); return }
            if (!root.captured) root.captureDefaults()
            const decoded = SettingsFile.decode(file.text())
            const v = decoded.values
            // Import the previous click behaviour once. Later preset changes never own these lists.
            if (v["config.desktopMenuItems"] === undefined) {
                const legacy = v["config.rootMenu"]
                if (legacy === "plan9") v["config.desktopMenuItems"] = ["terminal", "hide", "close", "workspaceTerminal", "separator", "windows"]
                if (legacy === "none") v["config.desktopMenuItems"] = ["workspaceTerminal"]
                if (legacy === "workstation") {
                    v["config.desktopMenuItems"] = ["terminal", "workspaceTerminal", "launcher", "separator", "settings", "admin", "panel:windows"]
                    if (v["config.desktopMiddleWindows"] === undefined) v["config.desktopMiddleWindows"] = true
                }
            }
            // GHOST got its launcher card on 2026-12-21: a desktop already in GHOST gets it too, unless it said no
            if (v["config.presetName"] === "GHOST" && v["config.launcherScan"] === undefined) v["config.launcherScan"] = true
            root.settingsError = decoded.error
            if (decoded.error) {
                root.presetStatus = decoded.error + ". Settings are read-only."
                console.warn(root.presetStatus)
            }
            // drop keys that no longer exist in the schema, so an old file cannot haunt RESET
            const known = {}
            for (const item of root.schema) known[root.id(item)] = true
            const clean = {}
            for (const k in v) if (known[k]) clean[k] = v[k]
            root.values = root.withoutRetired(clean)
            root.apply()
            root.inferPreset()
            root.refreshMonochrome()
            root.loaded = true             // after apply(): what is built on `loaded` (the bar) must see the final values
        }
        onLoadFailed: {
            if (root.safe && !root.safeHandled) { root.safeStart(); return }       // no settings, a colour pack perhaps
            if (!root.captured) root.captureDefaults()
            root.loaded = true
        }
    }
    FileView {
        id: presetFile
        property bool loadedOnce: false
        path: root.statePathOf("presets.json")
        printErrors: false
        watchChanges: root.remote                      // the application follows the presets the shell keeps
        onFileChanged: reload()
        onLoaded: {
            try {
                const o = JSON.parse(presetFile.text()) || ({})
                root.customPresets = Array.isArray(o.custom)
                    ? o.custom.filter(p => p && p.name && p.values).map(p => Object.assign({}, p, { values: root.withoutRetired(p.values) })) : []
                root.presetMemory = o.memory && typeof o.memory === "object" && !Array.isArray(o.memory) ? o.memory : ({})
                root.presetHistory = Array.isArray(o.history) ? o.history.slice(0, 10).map(root.withoutRetired) : []
                if (o.pushAfterReload === true) {                 // a preset switch reloaded us: send the new look out now
                    loadedOnce = true
                    root.pushAfterReload = false
                    root.savePresetData()
                    Themes.pushSoon()
                }
            } catch (e) {}
            loadedOnce = true
        }
        onLoadFailed: loadedOnce = true
    }
}
