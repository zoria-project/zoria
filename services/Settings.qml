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

Singleton {
    id: root

    property var values: ({})          // "config.barHeight" -> value
    property var defaults: ({})        // captured before anything is applied
    property bool loaded: false
    property bool captured: false
    property string requestedDomain: "PRESETS"
    property string shownPage: ""          // the page the settings window shows (IPC: panel page; tests)
    signal domainRequested(string domain)
    function openDomain(domain) {
        SystemSettings.refresh()
        requestedDomain = domain
        Panels.setOpen("cfg", true)
        domainRequested(domain)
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
        { key: "rec", label: "recording" },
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
        LOOK: "frame", INPUT: "system", CAPTURE: "system", PATHS: "system", LOCK: "system", GLOAM: "system", PLUGINS: "system"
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
            if (kind === "config" && !Config[what]) {
                const other = baseSchema.find(i => i.target === "config" && i.key === what)
                return "Needs “" + (other ? other.label : what) + "” on"
            }
        }
        return ""
    }
    readonly property var baseSchema: [
        { group: "PLUGINS", target: "config", key: "enabledPlugins", type: "list", label: "enabled plugins", editorOnly: true },
        { group: "RAVEN", target: "config", key: "ravenOn", type: "bool", label: "listen on this network (off: no port is open and no one sees this computer)", noPreset: true },
        { group: "RAVEN", target: "config", key: "ravenName", type: "string", label: "this computer's name to the others (empty: its host name)", noPreset: true },
        { group: "RAVEN", target: "config", key: "ravenDir", type: "string", label: "where received files go", noPreset: true },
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
          options: ["theme", "mono", "native", "pixel", "gray"] },
        { group: "LOOK", target: "config", key: "meterStyle", type: "enum", label: "meters and sliders",
          options: ["ascii", "blocks", "nerd", "smooth", "hairline"] },
        { group: "LOOK", target: "config", key: "surfaceStyle", type: "enum", label: "surface construction",
          options: ["hud", "glass", "flat", "bevel", "slab", "cell"] },
        { group: "LOOK", target: "config", key: "motionStyle", type: "enum", label: "motion family",
          options: ["none", "snappy", "fluid", "mechanical", "ritual"] },
        { group: "LOOK", target: "config", key: "scannerStyle", type: "enum", label: "window scanner, window menu and SONAR's map",
          options: ["hud", "inspector"], introducedBy: "SLAB WORKSPACE" },

        // ------------------------------------------------------------------ bar
        { group: "BAR", target: "config", key: "desktopLayout", type: "enum", label: "surface type",
          options: ["panel+dock", "panel", "bar"] },
        { group: "BAR", target: "config", key: "barPosition", type: "enum", label: "panel edge", options: ["top", "bottom"] },
        { group: "BAR", target: "config", key: "barHeight", type: "int", min: 24, max: 80, label: "bar height" },
        { group: "BAR", target: "config", key: "barMargin", type: "int", min: 0, max: 32, label: "bar margin" },
        { group: "BAR", target: "config", key: "clockFormat", type: "string", label: "clock format (HH:mm)" },
        { group: "BAR", target: "config", key: "clockDateFormat", type: "string", label: "date under the clock (ddd dd MMM)" },
        { group: "BAR", target: "config", key: "panelIconSize", type: "int", min: 18, max: 42, label: "integrated task icon size" },
        { group: "BAR", target: "config", key: "panelTaskLabels", type: "bool", label: "integrated task labels" },
        { group: "BAR", target: "config", key: "barLabelStyle", type: "enum", label: "system module labels",
          options: ["text", "nerd", "icons"] },
        { group: "BAR", target: "config", key: "barIslands", type: "bool", label: "bar groups on rounded islands", introducedBy: "STANDARD" },
        { group: "BAR", target: "config", key: "barStyle", type: "enum", label: "bar construction",
          options: ["hud", "taskbar", "plasma", "frontpanel", "workbench", "oia", "menubar"] },
        { group: "BAR", target: "config", key: "barAppName", type: "bool", label: "focused app name in the bar", introducedBy: "PORCELAIN" },
        { group: "BAR", target: "config", key: "barMenus", type: "bool", label: "text menus: File Options Window Help", introducedBy: "PROGMAN" },
        { group: "BAR", target: "config", key: "barModules", type: "modules", label: "modules on the bar" },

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
          options: ["floating", "shelf", "tiles", "taskstrip", "nextstep", "fkeys", "iconrow", "none"] },
        { group: "DOCK", target: "config", key: "dockPerDesktop", type: "bool", label: "this desktop only" },
        { group: "DOCK", target: "config", key: "dockPinsPerWorkspace", type: "bool", label: "pinned applications per workspace", noPreset: true,
          requires: ["config:dockPerDesktop"] },
        { group: "DOCK", target: "config", key: "dockWorkspacePins", type: "map", label: "pinned applications of each workspace", editorOnly: true, noPreset: true },
        { group: "DOCK", target: "config", key: "dockPins", type: "list", label: "dock pins (desktop ids)" },
        { group: "DOCK", target: "config", key: "launcherWidth", type: "int", min: 420, max: 1400, step: 10, label: "launcher width" },
        { group: "DOCK", target: "config", key: "launcherHeight", type: "int", min: 300, max: 1200, step: 10, label: "launcher height" },
        { group: "DOCK", target: "config", key: "launcherWideWidth", type: "int", min: 500, max: 1600, step: 10, label: "palette width" },
        { group: "DOCK", target: "config", key: "launcherWideHeight", type: "int", min: 300, max: 1200, step: 10, label: "palette height" },
        { group: "DOCK", target: "config", key: "launcherResults", type: "int", min: 10, max: 500, step: 10, label: "RUN results kept" },
        { group: "DOCK", target: "config", key: "launcherStyle", type: "enum", label: "launcher style",
          options: ["palette", "compact", "plasma", "plasma-fullscreen", "win7", "program-manager", "workbench", "nextstep", "menu-numbered", "run", "looking-glass", "command-center", "atelier"] },
        { group: "DOCK", target: "config", key: "workbenchDrawers", type: "bool", label: "drawers that open into windows", introducedBy: "DRAWERS" },
        { group: "DOCK", target: "config", key: "columnBrowser", type: "bool", label: "column-browser launcher", introducedBy: "SLAB WORKSPACE" },
        { group: "DOCK", target: "config", key: "programGroups", type: "bool", label: "group windows inside the program launcher", introducedBy: "PROGMAN" },
        { group: "DOCK", target: "config", key: "launcherAppsTab", type: "bool", label: "Apps tab in the palette launcher", introducedBy: "PORCELAIN" },
        { group: "DOCK", target: "config", key: "launcherGridColumns", type: "int", min: 0, max: 16, label: "app grid columns (0 = fit)", introducedBy: "BLACKOUT" },
        { group: "DOCK", target: "config", key: "launcherIconSize", type: "int", min: 0, max: 128, step: 4, label: "app grid icon size (0 = auto)", introducedBy: "BLACKOUT" },
        { group: "DOCK", target: "config", key: "launcherCorner", type: "enum", label: "launcher corner (center: the middle of the screen)",
          options: ["left", "right", "center"] },

        // ------------------------------------------------------------------ themes
        { group: "THEMES", target: "config", key: "themeToKde", type: "bool", label: "also restyle KDE apps", kdeOnly: true },
        { group: "THEMES", target: "config", key: "terminalPalette", type: "enum", label: "Terminal palette", options: ["auto", "aero", "tahoe", "dos", "win31", "ibm", "ibm-amber", "ibm-white", "tahoe-light", "amiga", "nextstep", "bsd", "rio", "midnight", "standard", "terminal", "shell"] },
        { group: "THEMES", target: "config", key: "themeToTerminal", type: "bool", label: "also restyle alacritty" },
        { group: "THEMES", target: "config", key: "themeToZed", type: "bool", label: "also restyle Zed (in this session only)", noPreset: true },
        { group: "THEMES", target: "config", key: "themeToShell", type: "bool", label: "also restyle fish" },
        // The id a preset gives its console palette when "Terminal palette" is auto. (It used to pick a fastfetch layout
        // too; fastfetch is no longer themed: your own fastfetch config is yours.)
        { group: "THEMES", target: "config", key: "fastfetchProfile", type: "string", label: "console palette of the preset", editorOnly: true },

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
        { group: "WORKSPACES", target: "config", key: "workspaceNames", type: "string", label: "workspace names, separated by commas" },

        // ------------------------------------------------------------------ wallpaper
        { group: "WALLPAPER", target: "config", key: "wallpaperDir", type: "string", label: "wallpaper folder (~/…)" },
        { group: "WALLPAPER", target: "config", key: "wallpaperTheme", type: "bool", label: "new wallpaper → new palette" },
        { group: "WALLPAPER", target: "config", key: "presetWallpaper", type: "string", label: "the preset's desktop picture (assets/wallpapers)", editorOnly: true },
        { group: "BEHAVIOUR", target: "config", key: "calendarSources", type: "string", label: "calendars: .ics files or folders, separated by commas", noPreset: true },
        { group: "WALLPAPER", target: "config", key: "wallpaperFromPreset", type: "bool", label: "show the preset's picture (off: your own wallpaper)", noPreset: true },

        // ------------------------------------------------------------------ critical warnings (services/Alerts.qml)
        { group: "ALERTS", target: "config", key: "alertsEnabled", type: "bool", label: "critical warnings in the bar", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertBattery", type: "int", min: 0, max: 30, label: "battery at or below (%; 0 never)", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertDisk", type: "int", min: 50, max: 100, label: "a disk full to (%; 100 never)", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertTemp", type: "int", min: 60, max: 120, label: "processor temperature at (°C)", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertSmart", type: "bool", label: "a disk reports it is failing (SMART)", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertOom", type: "bool", label: "a program was stopped for lack of memory", noPreset: true },
        { group: "ALERTS", target: "config", key: "alertUnits", type: "bool", label: "a service failed", noPreset: true },

        // ------------------------------------------------------------------ interface sounds (services/Sounds.qml)
        { group: "UI SOUNDS", target: "config", key: "sounds", type: "bool", label: "interface sounds", noPreset: true },
        { group: "UI SOUNDS", target: "config", key: "soundVolume", type: "real", min: 0, max: 1, step: 0.05, label: "volume", noPreset: true },
        { group: "UI SOUNDS", target: "config", key: "soundTyping", type: "bool", label: "typing in the shell's fields", noPreset: true },
        { group: "UI SOUNDS", target: "config", key: "soundPanels", type: "bool", label: "panels opening and closing", noPreset: true },
        { group: "UI SOUNDS", target: "config", key: "soundToggles", type: "bool", label: "switches and quick toggles", noPreset: true },
        { group: "UI SOUNDS", target: "config", key: "soundNotify", type: "bool", label: "notifications", noPreset: true },
        { group: "UI SOUNDS", target: "config", key: "soundAlerts", type: "bool", label: "critical warnings", noPreset: true },
        { group: "UI SOUNDS", target: "config", key: "soundWorkspaces", type: "bool", label: "another workspace", noPreset: true },
        { group: "UI SOUNDS", target: "config", key: "soundShutter", type: "bool", label: "a screenshot taken", noPreset: true },

        // ------------------------------------------------------------------ NOX, the local agent (services/Nox.qml)
        { group: "NOX", target: "config", key: "noxServer", type: "string", label: "llama-server address", noPreset: true },
        { group: "NOX", target: "config", key: "noxWorkspace", type: "string", label: "folder it works in (empty: the folder of what you send)", noPreset: true },
        { group: "NOX", target: "config", key: "noxModel", type: "string", label: "model (empty: what the server serves)", noPreset: true },
        { group: "NOX", target: "config", key: "noxMode", type: "enum", label: "what it is for", options: ["general", "desktop", "code"], noPreset: true },
        { group: "NOX", target: "config", key: "noxWrite", type: "enum", label: "changing files", options: ["ask", "allow", "never"], noPreset: true },
        { group: "NOX", target: "config", key: "noxExec", type: "enum", label: "running commands (always in its sandbox)", options: ["ask", "allow", "never"], noPreset: true },
        { group: "NOX", target: "config", key: "noxOutside", type: "enum", label: "files outside its folder", options: ["ask", "allow", "never"], noPreset: true },
        { group: "NOX", target: "config", key: "noxModelDirs", type: "string", label: "more folders with models (a:b)", noPreset: true },
        { group: "NOX", target: "config", key: "noxDownloadDir", type: "string", label: "where downloaded models go", noPreset: true },
        { group: "NOX", target: "config", key: "noxServerArgs", type: "string", label: "llama-server options when NOX starts a model", noPreset: true },
        { group: "NOX", target: "config", key: "noxAutoStart", type: "bool", label: "start the last model when no server answers", noPreset: true },
        { group: "NOX", target: "config", key: "noxInLauncher", type: "bool", label: "in the launcher: ? asks NOX", noPreset: true },
        { group: "NOX", target: "config", key: "noxInFiles", type: "bool", label: "on a right click: Send to NOX (desktop, launcher, file manager)", noPreset: true },
        { group: "NOX", target: "config", key: "noxInStrata", type: "bool", label: "in STRATA: a summary of the day", noPreset: true },
        { group: "NOX", target: "config", key: "noxInSonar", type: "bool", label: "in SONAR and the scanner: what a program is doing", noPreset: true },
        { group: "NOX", target: "config", key: "noxInSysadmin", type: "bool", label: "in SYSADMIN: ASK NOX about a view", noPreset: true },
        { group: "NOX", target: "config", key: "noxModelFile", type: "string", label: "the model last started here", noPreset: true, editorOnly: true },

        // ------------------------------------------------------------------ STRATA, the day journal (services/Journal.qml)
        { group: "STRATA", target: "config", key: "journal", type: "bool", label: "keep the day (on this computer only)", noPreset: true },
        { group: "STRATA", target: "config", key: "journalApps", type: "bool", label: "which application was in front (its name, never a title)", noPreset: true },
        { group: "STRATA", target: "config", key: "journalMusic", type: "bool", label: "what played", noPreset: true },
        { group: "STRATA", target: "config", key: "journalDir", type: "string", label: "folder of your entries (~/…)", noPreset: true },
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
        { group: "COLORS", target: "theme", key: "high", type: "color", label: "high intensity / title ink", introducedBy: "MAINFRAME GREEN" },
        { group: "COLORS", target: "theme", key: "hotkey", type: "color", label: "hotkey letter", introducedBy: "VGA BLUE" },
        { group: "COLORS", target: "theme", key: "shade", type: "color", label: "shadow cell", introducedBy: "VGA BLUE" },
        { group: "COLORS", target: "theme", key: "surface", type: "color", label: "window / card / overlay body", introducedBy: "PORCELAIN" },
        { group: "COLORS", target: "theme", key: "desktop", type: "color", label: "empty desktop (transparent: same as the background)", introducedBy: "RIO" },
        { group: "LOOK", target: "theme", key: "shadowBlur", type: "int", min: 0, max: 60, label: "soft shadow blur (px, 0 = hard offset)", introducedBy: "PORCELAIN" },
        { group: "LOOK", target: "theme", key: "shadowDy", type: "int", min: 0, max: 30, label: "soft shadow offset (px)", introducedBy: "PORCELAIN" },
        { group: "COLORS", target: "theme", key: "bevelLight", type: "color", label: "bevel light edge (empty = derived)", introducedBy: "SLAB WORKSPACE" },
        { group: "COLORS", target: "theme", key: "bevelDark", type: "color", label: "bevel dark edge (empty = derived)", introducedBy: "SLAB WORKSPACE" },
        { group: "COLORS", target: "theme", key: "panel", type: "color", label: "menu / status row", introducedBy: "VGA BLUE" },
        { group: "COLORS", target: "theme", key: "panelInk", type: "color", label: "menu / status row text", introducedBy: "VGA BLUE" },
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
        { group: "WORKSPACES", target: "config", key: "desktopIconsOn", type: "bool", label: "desktop icons (volumes, home, trash)", introducedBy: "DRAWERS" },
        { group: "WORKSPACES", target: "config", key: "desktopIconSide", type: "enum", label: "desktop icon edge", introducedBy: "DRAWERS", options: ["right", "left"] },
        { group: "WORKSPACES", target: "config", key: "desktopIconItems", type: "list", label: "desktop icon items (volumes, home, trash)", introducedBy: "DRAWERS" },
        { group: "WORKSPACES", target: "config", key: "desktopIconSize", type: "int", min: 24, max: 96, step: 4, label: "desktop icon size", introducedBy: "DRAWERS" },
        { group: "LOOK", target: "config", key: "liveGreen", type: "bool", label: "live state in green", introducedBy: "AURORA GLASS" },
        { group: "BAR", target: "config", key: "barCenterClock", type: "bool", label: "hour centred between two sunburst fans", introducedBy: "MIDNIGHT" },
        { group: "LOOK", target: "config", key: "borderGradient", type: "list", label: "edge gradient (two colours)", introducedBy: "AURORA GLASS" },
        { group: "LOOK", target: "config", key: "appearance", type: "enum", label: "appearance (PORCELAIN colours)", introducedBy: "PORCELAIN", options: ["light", "dark", "auto"] },
        { group: "AMBIENCE", target: "config", key: "glow", type: "real", min: 0, max: 1, step: 0.05, label: "neon glow", introducedBy: "NEON NOIR" },
        { group: "COLORS", target: "config", key: "glowColor", type: "color", label: "glow colour", introducedBy: "NEON NOIR" },
        { group: "COLORS", target: "theme", key: "bracketInk", type: "color", label: "HUD corner marks (transparent: the text colour)", introducedBy: "NET DIVE" },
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
        { group: "BEHAVIOUR", target: "config", key: "screensaverText", type: "string", label: "the bouncing word (empty: ReviSH)", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "desktopHints", type: "bool", label: "key hints on the empty desktop" },
        { group: "BEHAVIOUR", target: "config", key: "rootMenu", type: "enum", label: "click on the empty desktop", introducedBy: "RIO",
          options: ["none", "desktop", "workstation", "plan9"] },
        { group: "BEHAVIOUR", target: "config", key: "switcherStyle", type: "enum", label: "Wayfire: Alt+Tab (list: a classic vertical list)", options: ["list", "native"], only: "wayfire", noPreset: true },
        { group: "LOOK", target: "config", key: "frost", type: "real", min: 0, max: 1, step: 0.05, label: "frosted bar and floating panels", introducedBy: "POLAR LIGHT" },
        { group: "LOOK", target: "config", key: "cornerCut", type: "int", min: 0, max: 24, label: "cut corners on square panels (0 = none)", introducedBy: "GHOST" },
        { group: "COLORS", target: "config", key: "edgeLight", type: "color", label: "light along each panel's top edge (transparent: none)", introducedBy: "SLAB WORKSPACE" },
        { group: "BAR", target: "config", key: "barRule", type: "bool", label: "status line in the accent colour along the bar", introducedBy: "STANDARD" },
        { group: "BAR", target: "config", key: "launcherDot", type: "bool", label: "the launcher button as a red dot", introducedBy: "ATTACHE" },
        { group: "BAR", target: "config", key: "statusLeds", type: "bool", label: "hardware status LED strip on the bar", introducedBy: "ATTACHE" },
        { group: "LOOK", target: "config", key: "checkerTrim", type: "bool", label: "warped chessboard trim and pocket-watch ornaments", introducedBy: "LOOKING GLASS" },
        { group: "LOOK", target: "config", key: "slabRule", type: "color", label: "the rule under a slab (transparent: the accent colour)", introducedBy: "ATTACHE" },
        { group: "BAR", target: "config", key: "ribs", type: "bool", label: "ribbed grille in the middle of the bar", introducedBy: "PORCELAIN" },
        { group: "AMBIENCE", target: "config", key: "glitch", type: "bool", label: "arrival glitch (a 120 ms chromatic offset on notices)", introducedBy: "NEON NOIR" },
        { group: "LOOK", target: "config", key: "bevelDepth", type: "int", min: 1, max: 4, label: "bevel depth (px)", introducedBy: "SLAB WORKSPACE" },
        { group: "PARTS", target: "config", key: "frameFrom", type: "string", label: "native frame comes from preset", editorOnly: true, introducedBy: "PARTS" },
        { group: "PARTS", target: "config", key: "toolkitFrom", type: "string", label: "toolkit and icons come from preset", editorOnly: true, introducedBy: "PARTS" },
        { group: "PARTS", target: "config", key: "presetName", type: "string", label: "the preset last applied", editorOnly: true, noPreset: true, introducedBy: "PARTS" },
        { group: "PARTS", target: "config", key: "welcomeDone", type: "bool", label: "the first-run welcome was closed", editorOnly: true, noPreset: true, introducedBy: "PARTS" },
        { group: "LOOK", target: "config", key: "cellGrid", type: "bool", label: "snap sizes to whole character cells", introducedBy: "MAINFRAME GREEN" },
        { group: "LOOK", target: "config", key: "cellScale", type: "int", min: 0, max: 4, label: "cell scale (0 = by screen height; whole numbers)", introducedBy: "MAINFRAME GREEN" },
        { group: "LOOK", target: "config", key: "phosphor", type: "enum", label: "phosphor colour", introducedBy: "MAINFRAME GREEN", options: ["green", "amber", "white"] },
        { group: "AMBIENCE", target: "config", key: "flicker", type: "bool", label: "phosphor flicker (never under reduced motion)", introducedBy: "MAINFRAME GREEN" },
        { group: "BAR", target: "config", key: "oiaShow", type: "bool", label: "operator information row", introducedBy: "MAINFRAME GREEN" },
        { group: "BAR", target: "config", key: "pfRowShow", type: "bool", label: "PF-key row", introducedBy: "MAINFRAME GREEN" },
        { group: "CONTROL", target: "config", key: "prefsPanes", type: "bool", label: "settings window: an icon row chooses the pane", introducedBy: "SLAB WORKSPACE" },
        { group: "CONTROL", target: "config", key: "dotLeaders", type: "bool", label: "dot leaders: Volume . . . : 40", introducedBy: "MAINFRAME GREEN" },
        { group: "DOCK", target: "config", key: "launcherNumbered", type: "bool", label: "number plus Enter runs an entry", introducedBy: "MAINFRAME GREEN" },
        { group: "DOCK", target: "config", key: "fkeyBarShow", type: "bool", label: "function-key bar", introducedBy: "VGA BLUE" },
        { group: "LOOK", target: "config", key: "hotkeyHighlight", type: "bool", label: "highlight hotkey letters", introducedBy: "VGA BLUE" },
        { group: "LOOK", target: "config", key: "shadowCells", type: "int", min: 0, max: 4, label: "shadow cells under popups (columns)", introducedBy: "VGA BLUE" },
        { group: "LOOK", target: "config", key: "bordersDouble", type: "bool", label: "double-line frames", introducedBy: "VGA BLUE" },
        // Registered now, built later: dimmed with the reason (PRESETS 0.15 rule 7).
        { group: "AMBIENCE", target: "config", key: "bloom", type: "real", min: 0, max: 0.5, step: 0.05, label: "phosphor bloom", introducedBy: "MAINFRAME GREEN",
          available: false, unavailableReason: "Bloom needs its own text layer, which is not built yet" },
        { group: "AMBIENCE", target: "config", key: "curvature", type: "bool", label: "screen curvature", introducedBy: "MAINFRAME GREEN",
          available: false, unavailableReason: "Curvature is not built yet" },
        { group: "LOOK", target: "config", key: "colorVariant", type: "enum", label: "text-mode colour set", introducedBy: "VGA BLUE", options: ["VGA", "CGA", "EGA"],
          available: false, unavailableReason: "Only the 16 VGA colours are built" },
        { group: "AMBIENCE", target: "config", key: "speakerBeep", type: "bool", label: "PC-speaker beep for notifications", introducedBy: "VGA BLUE",
          available: false, unavailableReason: "No sound is shipped" },
        { group: "AMBIENCE", target: "config", key: "bootMemtest", type: "bool", label: "boot lines: a fake memory test", introducedBy: "VGA BLUE",
          available: false, unavailableReason: "Not built yet" },
        { group: "BEHAVIOUR", target: "config", key: "reducedMotion", type: "bool", label: "reduced motion" },
        { group: "AMBIENCE", target: "config", key: "aeroGloss", type: "real", min: 0, max: 0.75, step: 0.01, label: "glass gloss" },
        { group: "AMBIENCE", target: "config", key: "glassTint", type: "color", label: "glass tint (#RRGGBB)", introducedBy: "SKY GLASS" },
        { group: "AMBIENCE", target: "config", key: "glassTintAlpha", type: "real", min: 0.3, max: 0.9, step: 0.01, label: "glass tint opacity", introducedBy: "SKY GLASS" },
        { group: "AMBIENCE", target: "config", key: "glassHighlightBand", type: "bool", label: "glass diagonal highlight band", introducedBy: "SKY GLASS" },
        { group: "AMBIENCE", target: "config", key: "frameVariant", type: "enum", label: "glass frame colour", introducedBy: "SKY GLASS",
          options: ["Sky", "Twilight", "Sea", "Leaf", "Lime", "Pumpkin", "Blush", "Violet", "Slate", "Frost"] },
        { group: "AMBIENCE", target: "config", key: "glowFromIcon", type: "bool", label: "taskbar glow follows the icon's colour", introducedBy: "SKY GLASS" },
        { group: "AMBIENCE", target: "config", key: "jumpLists", type: "bool", label: "taskbar jump lists (right-click)", introducedBy: "SKY GLASS" },
        { group: "AMBIENCE", target: "config", key: "blurFallback", type: "enum", label: "glass blur request", introducedBy: "SKY GLASS",
          options: ["protocol", "none"] },
        { group: "AMBIENCE", target: "config", key: "aeroGlowTint", type: "color", label: "glow tint (#RRGGBB)" },
        { group: "AMBIENCE", target: "config", key: "aeroStartOrb", type: "bool", label: "start orb" },

        // ------------------------------------------------------------------ behaviour
        { group: "BEHAVIOUR", target: "config", key: "notifTimeout", type: "int", min: 1000, max: 30000, step: 500, label: "notification time (ms)" },
        { group: "BEHAVIOUR", target: "config", key: "notifMaxPopups", type: "int", min: 1, max: 10, label: "popups at once" },
        { group: "BEHAVIOUR", target: "config", key: "notifHistoryMax", type: "int", min: 10, max: 500, step: 10, label: "history kept" },
        { group: "BEHAVIOUR", target: "config", key: "notificationColorImages", type: "bool", label: "colour notification images" },
        { group: "BEHAVIOUR", target: "config", key: "notificationScrollable", type: "bool", label: "scroll long notifications" },
        { group: "BEHAVIOUR", target: "config", key: "notificationStyle", type: "enum", label: "notification construction",
          options: ["hud", "toast", "balloon", "dialog", "motif", "workbench"] },
        { group: "CONTROL", target: "config", key: "controlStyle", type: "enum", label: "control panel layout",
          options: ["hud", "compact", "classic", "dashboard", "cards", "looking-glass"] },
        { group: "CONTROL", target: "config", key: "quickToggles", type: "modules", label: "quick toggles", editorOnly: true },
        { group: "BEHAVIOUR", target: "config", key: "mediaColorArt", type: "bool", label: "colour album art" },
        { group: "BEHAVIOUR", target: "config", key: "mediaScrollText", type: "bool", label: "scroll long media text" },
        { group: "BEHAVIOUR", target: "config", key: "osdEnabled", type: "bool", label: "volume / brightness OSD" },
        { group: "BEHAVIOUR", target: "config", key: "sleepLockLid", type: "bool", label: "no-sleep also ignores the lid" },
        { group: "BEHAVIOUR", target: "config", key: "nightTemperature", type: "int", min: 2500, max: 6500, step: 100, label: "night light (K)" },
        { group: "BEHAVIOUR", target: "config", key: "clipboardPersist", type: "bool", label: "keep clipboard after app exits" },
        { group: "BEHAVIOUR", target: "config", key: "adminEmbeddedTerminal", type: "bool", label: "native admin PTYs" },
        { group: "BEHAVIOUR", target: "config", key: "timerKeepAwake", type: "bool", label: "countdown keeps the machine awake" },
        { group: "BEHAVIOUR", target: "config", key: "downloadParallel", type: "int", min: 1, max: 8, label: "parallel downloads" },
        { group: "BEHAVIOUR", target: "config", key: "sonarNewHosts", type: "bool", label: "SONAR: tell me when a program reaches a host for the first time", noPreset: true },
        { group: "BEHAVIOUR", target: "config", key: "netAlertMbps", type: "real", min: 0, max: 200, step: 1, label: "upload alert (Mb/s, 0 = off)" },

        // ------------------------------------------------------------------ lock screen
        { group: "LOCK", target: "config", key: "lockScan", type: "bool", label: "identity scan: the shell locks the screen itself (GHOST)", nativeOnly: true },
        { group: "LOCK", target: "config", key: "lockFollowTheme", type: "bool", label: "lock screen follows this theme", kdeOnly: true },
        { group: "LOCK", target: "config", key: "lockShowMedia", type: "bool", label: "show what is playing", kdeOnly: true },
        { group: "LOCK", target: "config", key: "lockShowBattery", type: "bool", label: "show the battery", kdeOnly: true },
        { group: "LOCK", target: "config", key: "lockShowNotifCount", type: "bool", label: "show how many notifications wait", kdeOnly: true },
        { group: "LOCK", target: "config", key: "lockShowLayout", type: "bool", label: "show the keyboard layout", kdeOnly: true },

        // ------------------------------------------------------------------ capture
        { group: "CAPTURE", target: "config", key: "screenshotDir", type: "string", label: "screenshots (~/…)" },
        { group: "CAPTURE", target: "config", key: "recordDir", type: "string", label: "recordings (~/…)" },
        { group: "CAPTURE", target: "config", key: "recordFps", type: "int", min: 15, max: 144, label: "recording fps" },
        { group: "CAPTURE", target: "config", key: "recordAudio", type: "bool", label: "record the output audio too" },
        { group: "CAPTURE", target: "config", key: "gifWidth", type: "int", min: 160, max: 1600, step: 20, label: "gif width" },
        { group: "CAPTURE", target: "config", key: "gifFps", type: "int", min: 5, max: 30, label: "gif fps" },

        // ------------------------------------------------------------------ KDE input (user level)
        { group: "INPUT", target: "kde", key: "cursorTheme", type: "enum", label: "cursor theme", options: root.cursorThemes },
        { group: "LOOK", target: "kde", key: "iconTheme", type: "icon", label: "Icon theme" },
        { group: "LOOK", target: "config", key: "avatar", type: "string", label: "your picture (a path; empty = ~/.face or the account's)", noPreset: true },
        { group: "LOOK", target: "config", key: "shellIconTheme", type: "shellicon", label: "Shell icon theme (not KDE)", noPreset: true,
          introducedBy: "SKY GLASS" },
        { group: "INPUT", target: "kde", key: "cursorSize", type: "enum", label: "cursor size", options: ["16", "24", "32", "48", "64"] },
        { group: "INPUT", target: "kde", key: "repeatDelay", type: "int", min: 150, max: 1200, step: 25, label: "key repeat delay (ms)" },
        { group: "INPUT", target: "kde", key: "repeatRate", type: "int", min: 5, max: 100, label: "key repeat rate (/s)" },
        { group: "INPUT", target: "kde", key: "numlock", type: "enum", label: "num lock at login", options: ["on", "off", "leave"] },
        { group: "INPUT", target: "kde", key: "doubleClick", type: "int", min: 150, max: 900, step: 25, label: "double click (ms)" },
        { group: "INPUT", target: "kde", key: "pointerSpeed", type: "int", min: -100, max: 100, step: 5, label: "pointer speed (%; 0 = as the mouse sends it)", nativeOnly: true },
        { group: "INPUT", target: "kde", key: "mouseAccel", type: "enum", label: "pointer acceleration", options: ["flat", "adaptive"], nativeOnly: true },
        { group: "INPUT", target: "kde", key: "scrollSpeed", type: "int", min: 25, max: 400, step: 25, label: "scrolling speed (%)", nativeOnly: true },
        { group: "INPUT", target: "kde", key: "naturalScroll", type: "enum", label: "natural (inverted) scrolling", options: ["off", "on"], nativeOnly: true },
        { group: "INPUT", target: "kde", key: "gestures", type: "enum", label: "touchpad gestures: sideways the desktops, up the overview, down the desktop, pinch the grid",
          options: ["on", "off"], nativeOnly: true, requires: [], unavailableOn: "labwc" },
        { group: "INPUT", target: "kde", key: "gestureFingers", type: "enum", label: "fingers for a gesture", options: ["3", "4"], nativeOnly: true, unavailableOn: "labwc" },
        { group: "INPUT", target: "kde", key: "layouts", type: "string", label: "keyboard layouts (pl,us)" },
        { group: "INPUT", target: "kde", key: "variants", type: "string", label: "layout variants (,dvorak)" },
        { group: "INPUT", target: "kde", key: "metaKey", type: "enum", label: "Meta alone opens",
          options: Compositor.nativeSession ? ["shell", "none"] : ["shell", "plasma", "none"] },
        { group: "INPUT", target: "kde", key: "switchKey", type: "enum", label: "layout switch",
          options: ["none", "grp:alt_shift_toggle", "grp:ctrl_shift_toggle", "grp:win_space_toggle", "grp:caps_toggle", "grp:alt_caps_toggle"] },

        // ------------------------------------------------------------------ paths & apps
        { group: "PATHS", target: "config", key: "terminal", type: "string", label: "terminal" },
        { group: "PATHS", target: "config", key: "fileManager", type: "string", label: "file manager" },
        { group: "PATHS", target: "config", key: "notesDir", type: "string", label: "notes (~/…)" },
        { group: "PATHS", target: "config", key: "downloadDir", type: "string", label: "downloads (~/…)" },

        // ------------------------------------------------------------------ GLOAM (its own config file)
        { group: "GLOAM", target: "gloam", key: "hwdec", type: "enum", label: "video decoding",
          options: ["nvdec-copy,vaapi-copy,no", "auto-copy-safe", "auto-safe", "vaapi-copy", "no"] },
        { group: "GLOAM", target: "gloam", key: "mpv_config", type: "bool", label: "read your mpv.conf" },
        { group: "GLOAM", target: "gloam", key: "mpv_scripts", type: "bool", label: "load your mpv lua scripts" },
        { group: "GLOAM", target: "gloam", key: "resume", type: "bool", label: "resume where you stopped" },
        { group: "GLOAM", target: "gloam", key: "slideshow_seconds", type: "int", min: 1, max: 60, label: "slideshow (s)" },
        { group: "GLOAM", target: "gloam", key: "search_limit", type: "int", min: 5, max: 60, step: 5, label: "search results per source" },
        { group: "GLOAM", target: "gloam", key: "search_sources", type: "string", label: "search sources" }
    ]

    // Whole looks, each written out in full in presets/<name>.json (presets/index.json gives their order), so applying one
    // always lands on exactly the same desktop no matter what was set before. revish-helper adapter presets reads the same files.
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
    // the gallery, the welcome or TUNER at all. REVISH_DMI stands in for the firmware (tests, and a look at it elsewhere).
    FileView { id: dmiFamily; path: "/sys/class/dmi/id/product_family"; blockLoading: true; printErrors: false }
    FileView { id: dmiVersion; path: "/sys/class/dmi/id/product_version"; blockLoading: true; printErrors: false }
    readonly property string machine: (Quickshell.env("REVISH_DMI") || (dmiFamily.text() + " " + dmiVersion.text())).toLowerCase()
    function offeredHere(p) {
        const only = String((p && p.onlyOn) || "")
        return !only.startsWith("dmi:") || machine.indexOf(only.slice(4).toLowerCase()) >= 0
    }
    // GHOST (formerly MAXIMALIST) is the shell's own look; the colour packs take a colour another preset does not set from it
    readonly property var maximalist: (builtinPresets.find(p => p.name === "GHOST") || { values: {} }).values

    property var customPresets: []
    property var presetHistory: []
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
            if (item.target === "system" || item.target === "gloam" || item.target === "kde" || item.key === "enabledPlugins" || item.noPreset) continue
            const value = get(item)
            // a colour is a QColor object here: JSON.stringify writes it as {}, so the saved snapshot (presets.json: the
            // undo history, custom presets) came back black. Keep the text form.
            out[id(item)] = item.type === "color" ? String(value) : Array.isArray(value) ? value.slice() : value
        }
        return out
    }
    // While a whole set of values is written (a preset, a revert, a slot, imported changes), the knobs that recolour other
    // knobs (phosphor, appearance, frame variant) must not fire: the set already holds the colours it wants. A revert writes
    // every knob, defaults included, so without this the default phosphor "green" repainted any restored state as the 3270.
    property bool bulk: false
    // A knob that only does something in a KDE session (it feeds Plasma's locker, KDE's colour scheme, ...) is left out
    // of the settings pages on Hyprland, Wayfire and labwc instead of being shown as a switch that does nothing.
    function shown(item) { return !(item.kdeOnly && Compositor.nativeSession) && !(item.nativeOnly && !Compositor.nativeSession) && (!item.only || item.only === Compositor.backend) }
    function applyPresetValues(values) {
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
    function applyPreset(preset) {
        if (!preset || !preset.values) return
        presetHistory = [Object.assign(fullState(), { "config.presetName": Config.presetName })].concat(presetHistory).slice(0, 10)       // REVERT goes back to this
        switchTo(Object.assign({}, preset.values, { "config.presetName": preset.name }), "applied " + preset.name + " · previous state available")
    }
    // A switch writes the settings the next shell starts from and reloads at once. Nothing is restyled live first: that
    // took 60-740 ms of morphing through half-old, half-new states, then a fixed 1.2 s wait, all thrown away by the
    // reload (2.0-2.6 s in all; now the reload alone). What a preset does not own (noPreset) is carried over; the new
    // shell pushes the look out to GTK, Qt, the compositor and the terminal once it is up (pushAfterReload).
    function switchTo(presetValues, status) {
        const byId = {}
        for (const item of schema) byId[id(item)] = item
        const next = {}
        for (const item of schema) if (item.noPreset && values.hasOwnProperty(id(item))) next[id(item)] = values[id(item)]
        if (Config.enabledPlugins.length) next["config.enabledPlugins"] = Config.enabledPlugins.slice()
        for (const key in presetValues) {
            const item = byId[key]
            // noPreset values stay as they are, except the name of the preset itself (and a revert carries the old one)
            if (!item || item.target === "system" || item.target === "gloam" || item.target === "kde" || (item.noPreset && key !== "config.presetName")) continue
            const v = coerce(item, presetValues[key])
            next[key] = item.type === "color" ? String(v) : Array.isArray(v) ? v.slice() : v
        }
        values = next
        file.setText(JSON.stringify(next, null, 2) + "\n")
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
        if (presetHistory.length === 0) return false
        const state = presetHistory[0]
        presetHistory = presetHistory.slice(1)
        switchTo(state, "restored the previous state")
        return true
    }
    function saveCustomPreset(name) {
        const n = String(name || "").trim()
        if (n === "") { presetStatus = "give the preset a name"; return false }
        const upper = n.toUpperCase()
        if (builtinPresets.some(p => p.name.toUpperCase() === upper)) {
            presetStatus = "a built-in preset already has that name"
            return false
        }
        const item = { name: n, about: "user preset · complete saved state", values: fullState(), custom: true }
        customPresets = customPresets.filter(p => p.name.toUpperCase() !== upper).concat([item])
        savePresetData()
        presetStatus = "saved custom preset " + n
        return true
    }
    function deleteCustomPreset(name) {
        const n = String(name || "").toUpperCase()
        const next = customPresets.filter(p => p.name.toUpperCase() !== n)
        if (next.length === customPresets.length) return false
        customPresets = next
        savePresetData()
        presetStatus = "deleted custom preset " + name
        return true
    }
    function savePresetData() {
        if (presetFile.loadedOnce)
            presetFile.setText(JSON.stringify({ custom: customPresets, history: presetHistory, pushAfterReload: pushAfterReload }, null, 2) + "\n")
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
    readonly property bool gloamLoaded: zoeFile.loadedOnce
    property var gloam: ({})      // the app's own config file
    property var kde: ({})           // KDE's own input settings (read through the script)
    property var cursorThemes: ["breeze_cursors"]
    property var iconThemes: [{ value: "breeze", label: "Breeze" }]
    readonly property var iconChoices: [{value: "@mono", label: "Mono — recolour selected set"}, {value: "@native", label: "Native — ReviSH tiles"}].concat(iconThemes)
    function chooseIcons(value) {
        const mode = schema.find(i => i.target === "config" && i.key === "iconStyle")
        set(mode, value === "@mono" ? "mono" : value === "@native" ? "native" : "theme")
        if (!value.startsWith("@")) set(schema.find(i => i.target === "kde" && i.key === "iconTheme"), value)
    }
    // The shell's own icon theme: independent of KDE. The choice is written to a state file that the session supervisor turns into
    // QS_ICON_THEME, so it takes a restart of the shell (the supervisor starts it again) and never touches kdeglobals.
    readonly property var shellIconChoices: [{ value: "@kde", label: "Follow the desktop (KDE)" }].concat(iconThemes)
    property string iconStatus: ""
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
            if (Quickshell.env("REVISH_SUPERVISED") === "1") { root.iconStatus = "restarting the shell"; shellRestart.restart() }
            else root.iconStatus = "restart the shell to apply " + (wanted === "" ? "the desktop theme" : wanted)
        }
    }
    Timer { id: shellRestart; interval: 400; onTriggered: { file.waitForJob(); Qt.quit() } }
    Process {
        id: shellMono
        stdout: StdioCollector { onStreamFinished: Config.iconThemeMonochrome = text.trim() === "true" }
    }
    // Which recolouring applies follows the theme the shell really uses: its own when one is chosen, else the desktop's.
    function refreshMonochrome() {
        if (Config.shellIconTheme !== "") {
            shellMono.command = [Quickshell.shellPath("bin/revish-helper"), "mono-theme", Config.shellIconTheme]
            shellMono.running = true
        } else if (kde.iconMonochrome === "true") Config.iconThemeMonochrome = true
        else {
            // none chosen here or in the session: the helper says what the theme it falls back on is (it may be one
            // of the monochrome sets ReviSH installs, which must be drawn in the surface's ink)
            shellMono.command = [Quickshell.shellPath("bin/revish-helper"), "mono-theme", ""]
            shellMono.running = true
        }
    }
    property var fontFamilies: ["Iosevka Nerd Font", "monospace"]
    function id(item) { return item.target + "." + item.key }
    function get(item) {
        if (item.target === "system") return SystemSettings.values[item.key]
        if (item.target === "gloam") return gloam[item.key]
        if (item.target === "kde") return kde[item.key] !== undefined ? kde[item.key] : ""
        return object(item.target)[propName(item)]
    }
    function changed(item) { return values.hasOwnProperty(id(item)) }
    readonly property int changedCount: Object.keys(values).length

    function coerce(item, v) {
        if (item.type === "list" || item.type === "modules") {
            if (Array.isArray(v)) return v.slice()
            return String(v).split(",").map(x => x.trim()).filter(x => x !== "")
        }
        if (item.target === "kde") return String(v)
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
    function set(item, v) {
        v = coerce(item, v)
        if (item.target === "system") { SystemSettings.set(item.key, v); return }
        if (item.target === "gloam") {
            const z = Object.assign({}, gloam)
            z[item.key] = v
            gloam = z
            zoeFile.setText(JSON.stringify(z, null, 2) + "\n")
            return
        }
        if (item.target === "kde") {
            const k = Object.assign({}, kde)
            k[item.key] = v
            kde = k
            kdeQueue.push([item.key, String(v)])
            kdeNext()
            return
        }
        object(item.target)[propName(item)] = v
        const o = Object.assign({}, values)
        o[id(item)] = item.type === "color" ? String(v) : v
        values = o
        save()
        if (item.target === "config" && item.key === "frameVariant" && !bulk) applyFrameVariant(v)
        if (item.target === "config" && item.key === "shellIconTheme" && loaded) {
            shellIconSet.wanted = v
            shellIconSet.command = [Quickshell.shellPath("bin/revish-helper"), "shell-icons"].concat(v === "" ? ["clear"] : ["set", v])
            shellIconSet.running = true
        }
        if (item.target === "config" && item.key === "phosphor" && loaded && !bulk) applyPhosphor(v)
        if (item.target === "config" && (item.key === "frameFrom" || item.key === "toolkitFrom") && loaded)
            Quickshell.execDetached([Quickshell.shellPath("bin/revish-helper"), "apply", "source", item.key === "frameFrom" ? "frame" : "toolkit", String(v)])
        if (item.target === "config" && item.key === "appearance" && loaded && !bulk) applyAppearance(v)
        if (item.target === "config" && item.key === "pfRowShow" && Config.barStyle === "oia" && Cell.h > 0)
            Config.baseBarHeight = Math.round(Cell.h / Config.uiScaleFactor) * (v ? 2 : 1)           // the PF row is the bar's upper row
        if (item.target === "config" && (["switcherStyle", "frameScale"].indexOf(item.key) >= 0 || item.only) && loaded) {
            if (item.key === "frameScale" && Compositor.labwc)
                Quickshell.execDetached([Quickshell.shellPath("bin/revish-helper"), "labwc", "set", "frameScale", String(v)])
            else
                Quickshell.execDetached([Quickshell.shellPath("bin/revish-helper"), "apply", "option", item.key, String(v)])
        }
        if (item.target === "config" && item.key === "themeToZed" && loaded)
            Quickshell.execDetached([Quickshell.shellPath("bin/revish-helper"), "apply", "option", "themeZed", String(v)])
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
                  "theme.accent", "theme.onAccent", "theme.critical", "theme.amber", "theme.liveColor", "theme.high", "theme.hotkey", "theme.shade", "theme.panel",
                  "theme.panelInk", "theme.surface", "theme.bevelLight", "theme.bevelDark", "theme.opacityBar", "theme.opacityDock", "theme.opacityPanel",
                  "theme.opacityOverlay", "theme.bracketInk", "config.glowColor", "config.auroraA", "config.auroraB", "config.liveGreen"],
        type: ["theme.font", "theme.fontDisplay", "theme.terminalFont", "theme.fontSmall", "theme.fontNormal", "theme.fontLarge", "theme.fontClock"],
        motion: ["theme.anim", "config.motionStyle", "config.reducedMotion", "config.dockBounce", "config.dockMagnify"],
        ambience: ["config.crtEffects", "config.scanlineOpacity", "config.grainOpacity", "config.typewriter", "config.typewriterSpeed", "config.idleFadeSeconds",
                   "config.flicker", "config.bloom", "config.glow",
                   "config.glitch", "config.auroraOn", "config.auroraSpeed", "config.visualizer", "config.visualizerStyle", "config.visualizerDesktop",
                   "config.frost"],
        frame: ["theme.radius", "theme.shadow", "theme.shadowColor", "theme.shadowBlur", "theme.shadowDy", "theme.border", "theme.gap", "theme.pad",
                "theme.brackets", "theme.bracket", "theme.bracketThickness", "config.borderGradient",
                "config.flatBorders", "config.tonal", "config.bevelDepth", "config.shadowCells", "config.bordersDouble", "config.frameFrom"],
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
    // knobs that recolour other knobs when set (appearance, phosphor) are not part of a slot: the colours themselves are
    readonly property var slotSkip: ["config.appearance", "config.phosphor"]
    function slotItems(slot) {
        return schema.filter(i => (i.target === "theme" || i.target === "config") && !i.noPreset && !i.editorOnly && slotSkip.indexOf(id(i)) < 0
            && slotOf(i) === slot && (presetKeys[id(i)] === true || slotKeys[slot] && slotKeys[slot].indexOf(id(i)) >= 0))
    }
    // Public names that changed (third-party marks out, PRESETS D17b); a saved name still finds its preset.
    readonly property var formerPresetNames: ({ "FRUTIGER": "SKY GLASS", "AERO": "SKY GLASS", "IBM 3270": "MAINFRAME GREEN",
        "MS-DOS": "VGA BLUE", "NEXTSTEP": "SLAB WORKSPACE", "WINDOWS 3.1": "PROGMAN", "AMIGA WORKBENCH": "DRAWERS", "BLACK/RED BSD": "BLACK/RED",
        "MAXIMALIST": "GHOST" })
    function presetByName(name) {
        const now = formerPresetNames[name] || name
        return builtinPresets.find(p => p.name === now) || customPresets.find(p => p.name === name) || null
    }
    // what a preset says for one knob: its own value, else the shipped default
    function valueFor(preset, item) {
        const key = id(item)
        return preset && preset.values && preset.values.hasOwnProperty(key) ? preset.values[key] : defaults[key]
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
        const preset = presetByName(Config.presetName)
        if (preset) set(entry.item, valueFor(preset, entry.item))
    }
    function resetAllOverrides() {
        const preset = presetByName(Config.presetName)
        if (!preset) return
        presetHistory = [fullState()].concat(presetHistory).slice(0, 10)
        const list = overrides()
        bulk = true
        try { for (const e of list) set(e.item, valueFor(preset, e.item)) } finally { bulk = false }
        presetStatus = "back to the values of " + preset.name
        savePresetData()
    }
    // The settings window's "changed" mark and its reset: a knob differs when it is not what the applied preset says
    // (or, with no preset applied or for a knob no preset sets, when it is not the shipped default). KDE, system and
    // Gloam knobs belong to other programs and are never marked.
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
    readonly property var removedPresets: ["OCCULT", "NOIR"]        // taken out (PRESETS D24): their users start again from STANDARD
    // The former sub-presets (PRESETS D33): no longer offered (their values are kept in presets/variants). A session on
    // one keeps every setting it has; only the name it shows becomes its family's.
    readonly property var foldedPresets: ({ "GRAPHITE FLOW": "STANDARD", "MIDNIGHT": "STANDARD", "POLAR LIGHT": "PORCELAIN",
        "AURORA GLASS": "SKY GLASS", "DRAWERS": "PROGMAN", "VGA BLUE": "PROGMAN", "MAINFRAME GREEN": "PROGMAN",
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
        if (scores[0].score < 0.75 || scores[0].score - scores[1].score < 0.2) return
        const item = schema.find(i => i.target === "config" && i.key === "presetName")
        if (item) set(item, scores[0].name)
    }
    function restore(item) {
        const preset = item.noPreset ? null : presetByName(Config.presetName)
        if (preset) set(item, valueFor(preset, item))
        else reset(item)
    }
    // every differing knob of one settings page at once; "revert" undoes it like a preset
    function restoreGroup(group) {
        const list = schema.filter(i => i.group === group && !i.editorOnly && shown(i) && differs(i))
        if (!list.length) return
        presetHistory = [fullState()].concat(presetHistory).slice(0, 10)
        bulk = true
        try { for (const i of list) restore(i) } finally { bulk = false }
        presetStatus = list.length + " settings back to " + (Config.presetName || "the defaults")
        savePresetData()
    }
    // export and import of the overrides as one JSON file in the home folder (the same file is the share format)
    readonly property string exportPath: (Quickshell.env("HOME") || "") + "/revish-my-changes.json"
    property string changesStatus: ""
    function exportChanges() {
        const o = {}
        for (const e of overrides()) o[e.id] = e.now
        const doc = JSON.stringify({ format: "revish-changes", base: Config.presetName, changes: o }, null, 2) + "\n"
        exportFile.setText(doc)
        changesStatus = "wrote " + Object.keys(o).length + " changes to " + exportPath
    }
    function importChanges() {
        let doc = null
        try { doc = JSON.parse(exportFile.text()) } catch (e) {}
        if (!doc || doc.format !== "revish-changes" || !doc.changes) { changesStatus = "no valid file at " + exportPath; return }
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
                 scrim: "#40202225", terminal: "tahoe-light" },
        dark: { bg: "#1c1c1e", panel: "#2c2c2e", surface: "#2c2c2e", bgAlt: "#3a3a3c", bgRaised: "#3a3a3c", fg: "#f5f5f7", fgDim: "#a1a1a6", fgFaint: "#6e6e73",
                line: "#48484a", lineDim: "#38383a", accent: "#0a84ff", onAccent: "#ffffff", critical: "#ff453a", amber: "#ff9f0a", shadowColor: "#66000000",
                scrim: "#80000000", terminal: "tahoe" }
    })
    readonly property bool platformDark: Qt.styleHints.colorScheme === Qt.Dark
    function applyAppearance(name) {
        const resolved = name === "auto" ? (platformDark ? "dark" : "light") : name
        const p = appearances[resolved]
        if (!p) return
        for (const k of ["bg", "panel", "surface", "bgAlt", "bgRaised", "fg", "fgDim", "fgFaint", "line", "lineDim", "accent", "onAccent", "critical", "amber", "shadowColor", "scrim"])
            set(schema.find(i => i.target === "theme" && i.key === k), p[k])
        set(schema.find(i => i.target === "config" && i.key === "terminalPalette"), p.terminal)
        Quickshell.execDetached([Quickshell.shellPath("bin/revish-helper"), "apply", "appearance", resolved])
        Themes.pushSoon()
    }
    Connections { target: Qt.styleHints; function onColorSchemeChanged() { if (Config.appearance === "auto" && root.loaded) root.applyAppearance("auto") } }
    // The 3270 phosphor recolours the shell, the terminal and the toolkit scheme (PRESETS 4.12). Every colour stays editable afterwards.
    readonly property var phosphors: ({
        green: { fg: "#33ff33", fgDim: "#1fa01f", fgFaint: "#145214", line: "#1f8f1f", lineDim: "#145214", accent: "#33ff33", high: "#b8ffb8", bgAlt: "#0a1f0a", terminal: "ibm" },
        amber: { fg: "#ffb000", fgDim: "#a87400", fgFaint: "#5a3d00", line: "#a87400", lineDim: "#5a3d00", accent: "#ffb000", high: "#ffd98a", bgAlt: "#1f1500", terminal: "ibm-amber" },
        white: { fg: "#e0e0e0", fgDim: "#9a9a9a", fgFaint: "#4a4a4a", line: "#8a8a8a", lineDim: "#4a4a4a", accent: "#e0e0e0", high: "#ffffff", bgAlt: "#151515", terminal: "ibm-white" }
    })
    function applyPhosphor(name) {
        const p = phosphors[name]
        if (!p) return
        for (const k of ["fg", "fgDim", "fgFaint", "line", "lineDim", "accent", "high", "bgAlt"])
            set(schema.find(i => i.target === "theme" && i.key === k), p[k])
        set(schema.find(i => i.target === "theme" && i.key === "bgRaised"), p.bgAlt)
        set(schema.find(i => i.target === "theme" && i.key === "panelInk"), p.fg)
        set(schema.find(i => i.target === "config" && i.key === "terminalPalette"), p.terminal)
        Quickshell.execDetached([Quickshell.shellPath("bin/revish-helper"), "apply", "phosphor", name])
        Themes.pushSoon()
    }
    // A frame colour variant changes the glass tint and the glow only (PRESETS 5.5). Both stay editable afterwards.
    property var frameVariants: []
    function applyFrameVariant(name) {
        const v = frameVariants.find(x => x.name === name)
        if (!v) return
        set(schema.find(i => i.target === "config" && i.key === "glassTint"), v.tint)
        set(schema.find(i => i.target === "config" && i.key === "aeroGlowTint"), v.glow)
        Quickshell.execDetached([Quickshell.shellPath("bin/revish-helper"), "apply", "variant", name])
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
        if (item.target === "system" || item.target === "gloam" || item.target === "kde") return   // not ours to reset
        const key = id(item)
        if (defaults.hasOwnProperty(key)) object(item.target)[propName(item)] = defaults[key]
        const o = Object.assign({}, values)
        delete o[key]
        values = o
        save()
    }
    function resetAll() {
        if (!captured) captureDefaults()
        for (const item of schema) {
            if (item.target === "system" || item.target === "gloam" || item.target === "kde" || item.key === "enabledPlugins" || item.noPreset) continue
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

    function captureDefaults() {
        const d = {}
        for (const item of schema) {
            if (item.target === "system" || item.target === "gloam" || item.target === "kde") continue
            d[id(item)] = get(item)
        }
        defaults = d
        captured = true
    }
    function apply() {
        for (const item of schema) {
            if (item.target === "system" || item.target === "gloam" || item.target === "kde") continue
            const key = id(item)
            if (values.hasOwnProperty(key)) object(item.target)[propName(item)] = coerce(item, values[key])
        }
    }
    function save() {
        if (loaded) file.setText(JSON.stringify(values, null, 2) + "\n")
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
        paletteStatus = "reading…"
        const cmd = [Quickshell.shellPath("bin/revish-helper"), "palette",
                     kind === "wallpaper" ? "--wallpaper" : kind === "scheme" ? "--scheme" : "--kde"]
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
            }
        }
    }

    // GLOAM keeps its own json; the panel edits it in place (the app reads it when it starts). Until GLOAM has run once
    // under its new name, its settings are still in ZOETROPE's folder (GLOAM moves that folder when it starts).
    readonly property string appConfig: Quickshell.env("XDG_CONFIG_HOME") || (Quickshell.env("HOME") + "/.config")
    Process {
        running: true
        command: ["sh", "-c", '[ -e "$1/gloam/config.json" ] || [ ! -e "$1/zoetrope/config.json" ] || echo former', "sh", root.appConfig]
        stdout: StdioCollector { onStreamFinished: if (text.trim() === "former") zoeFile.path = root.appConfig + "/zoetrope/config.json" }
    }
    FileView {
        id: zoeFile
        property bool loadedOnce: false
        path: root.appConfig + "/gloam/config.json"
        printErrors: false
        onLoaded: {
            try {
                root.gloam = JSON.parse(zoeFile.text()) || ({})
            } catch (e) {
                root.gloam = ({})
            }
            loadedOnce = true
        }
        onLoadFailed: loadedOnce = true
    }

    // ------------------------------------------------------------------ safe mode (ROADMAP 35)
    // The session's supervisor starts the shell with REVISH_SAFE=1 after it died right after starting twice in a row
    // (scripts/session-common.sh). The settings and the colour pack are then put aside, not read: the shell comes up on
    // its built-in defaults and says so (modules/help/SafeNotice.qml). Nothing is deleted: RESTORE puts them back and
    // reloads, and the files stay beside the settings as *.broken-<time>.json either way.
    readonly property string runtimeDir: Quickshell.env("XDG_RUNTIME_DIR") || "/tmp"
    readonly property bool safe: Quickshell.env("REVISH_SAFE") === "1" && safeOff.text().trim() !== "off"
    property bool safeHandled: false
    property string safeAside: ""              // where the settings were put, "" when there were none
    property bool safeNotice: false            // the notice is showing
    FileView { id: safeOff; path: root.runtimeDir + "/revish-safe-off"; blockLoading: true; printErrors: false }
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
                  "sh", root.safeAside, root.runtimeDir + "/revish-safe-off"]
        onExited: ShellLock.reload(true)
    }

    FileView {
        id: file
        path: Quickshell.statePath("settings.json")
        printErrors: false
        onLoaded: {
            if (root.safe && !root.safeHandled) { root.safeStart(); return }
            if (!root.captured) root.captureDefaults()
            let v = ({})
            try {
                v = JSON.parse(file.text()) || ({})
            } catch (e) {
                v = ({})
            }
            // drop keys that no longer exist in the schema, so an old file cannot haunt RESET
            const known = {}
            for (const item of root.schema) known[root.id(item)] = true
            const clean = {}
            for (const k in v) if (known[k]) clean[k] = v[k]
            // Retired CDE selections fall back to the supported default family.
            if (clean["config.iconStyle"] === "cde") clean["config.iconStyle"] = "theme"
            if (clean["config.fastfetchProfile"] === "cde") clean["config.fastfetchProfile"] = "maximalist"
            root.values = clean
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
        path: Quickshell.statePath("presets.json")
        printErrors: false
        onLoaded: {
            try {
                const o = JSON.parse(presetFile.text()) || ({})
                root.customPresets = Array.isArray(o.custom) ? o.custom.filter(p => p && p.name && p.values) : []
                root.presetHistory = Array.isArray(o.history) ? o.history.slice(0, 10) : []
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
