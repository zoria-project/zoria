// Themes.qml — colour packs, the cycle key, and pushing the same colours out to the rest
// of the system (KDE colour scheme, alacritty, fish).
//
// A PRESET (TUNER → PRESETS) is a whole look: geometry, ambience, icons, colours.
// A THEME is only the palette, laid over whatever preset is on — so you can keep the
// maximalist frame and still run Gruvbox.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config
import "palette.js" as Palette

Singleton {
    id: root

    property string current: ""          // "" = whatever the preset/TUNER left behind
    property string status: ""

    // bg, bgAlt, bgRaised, fg, fgDim, fgFaint, line, lineDim, accent, onAccent, critical, amber
    readonly property var presetPacks: Settings.presets.map(p => {
        const colors = {}
        const keys = ["bg", "bgAlt", "bgRaised", "fg", "fgDim", "fgFaint", "line", "lineDim", "accent", "onAccent", "critical", "amber"]
        for (const key of keys) colors[key] = p.values["theme." + key] !== undefined
            ? p.values["theme." + key] : Settings.maximalist["theme." + key]
        for (const key of ["surface", "panel"]) if (p.values["theme." + key] !== undefined) colors[key] = p.values["theme." + key]
        return { name: p.name, about: "Palette from " + p.name, colors: colors }
    })
    readonly property var packs: presetPacks.concat(extraPacks.filter(p => !presetPacks.some(s => s.name === p.name))).concat(ownPacks)
    // ---- palettes of your own (Settings → Colours, modules/settings/OwnPalettes.qml): the colours as they are, kept
    // under a name (Config.ownPalettes: name -> the twelve colours); they join the switch and the cycle key
    readonly property var packKeys: ["bg", "bgAlt", "bgRaised", "fg", "fgDim", "fgFaint", "line", "lineDim", "accent", "onAccent", "critical", "amber"]
    readonly property var ownPacks: {
        const m = Config.ownPalettes || {}
        return Object.keys(m).sort().map(n => ({ name: n, about: "yours", colors: m[n], own: true }))
    }
    function keepOwn(name) {
        const n = String(name).trim().toUpperCase()
        if (n === "") return
        const colors = {}
        for (const k of packKeys) colors[k] = String(Theme[k])
        const m = Object.assign({}, Config.ownPalettes || {})
        m[n] = colors
        Settings.set(Settings.schema.find(i => i.key === "ownPalettes"), m)
        current = n
        save()
    }
    // a new palette out of a few colours (palette.js), as it would be worn: { name, colors, moved, dark }, or null. A name
    // that is taken gets a number: nothing that is there is written over.
    function composed(text) {
        const asked = Palette.parse(text)
        const made = asked ? Palette.compose(asked.given) : null
        if (!made) return null
        let n = asked.name
        for (let i = 2; pack(n); i++) n = asked.name + " " + i
        return Object.assign({ name: n }, made)
    }
    function wearNew(made) {
        const m = Object.assign({}, Config.ownPalettes || {})
        m[made.name] = made.colors
        Settings.set(Settings.schema.find(i => i.key === "ownPalettes"), m)
        apply(made.name)
    }
    // the colours before the last ones NOX put on, for one step back (nothing kept over a restart)
    property var before: null
    function remember() {
        const values = {}
        for (const key of packKeys.concat(["surface", "panel"])) values[key] = String(Theme[key])
        before = { current: current, values: values }
    }
    function undo() {
        if (!before) return false
        const was = before
        before = null
        for (const item of Settings.schema) if (item.target === "theme" && was.values[item.key] !== undefined) Settings.set(item, was.values[item.key])
        current = was.current
        status = current
        save()
        pushSoon()
        return true
    }
    function forgetOwn(name) {
        const m = Object.assign({}, Config.ownPalettes || {})
        delete m[name]
        Settings.set(Settings.schema.find(i => i.key === "ownPalettes"), m)
        if (current === name) { current = ""; save() }
    }
    // The packs beside the presets' own: the shell's two plain ones and the six community palettes people ask for most
    // (cut down from twenty-two on 2026-12-10, ROADMAP 79; the rest are in .work/removed-colours). Your own are made in
    // Settings → Colours (services/Themes.qml ownPacks).
    readonly property var extraPacks: [
        {
            name: "MONOCHROME", about: "the original: black paper, white ink, nothing else",
            colors: { bg: "#0c0d0f", bgAlt: "#121417", bgRaised: "#1a1c1f", fg: "#e8ecf0",
                fgDim: "#82868c", fgFaint: "#4a4d52", line: "#c9cdd2", lineDim: "#2e3136",
                accent: "#e8ecf0", onAccent: "#0c0d0f", critical: "#ff5f46", amber: "#ffcd50" }
        },
        {
            name: "GRUVBOX", about: "warm retro terminal, amber on brown-black",
            colors: { bg: "#1d2021", bgAlt: "#282828", bgRaised: "#3c3836", fg: "#ebdbb2",
                fgDim: "#a89984", fgFaint: "#665c54", line: "#d79921", lineDim: "#504945",
                accent: "#d79921", onAccent: "#1d2021", critical: "#fb4934", amber: "#fabd2f" }
        },
        {
            name: "NORD", about: "cold grey-blue, low contrast, very quiet",
            colors: { bg: "#2e3440", bgAlt: "#3b4252", bgRaised: "#434c5e", fg: "#eceff4",
                fgDim: "#a9b4c6", fgFaint: "#697285", line: "#88c0d0", lineDim: "#3b4252",
                accent: "#88c0d0", onAccent: "#2e3440", critical: "#bf616a", amber: "#ebcb8b" }
        },
        {
            name: "MOCHA", about: "catppuccin mocha: soft violet dark",
            colors: { bg: "#1e1e2e", bgAlt: "#181825", bgRaised: "#313244", fg: "#cdd6f4",
                fgDim: "#a6adc8", fgFaint: "#6c7086", line: "#cba6f7", lineDim: "#313244",
                accent: "#cba6f7", onAccent: "#1e1e2e", critical: "#f38ba8", amber: "#f9e2af" }
        },
        {
            name: "TOKYO", about: "tokyo night: blue neon on ink",
            colors: { bg: "#1a1b26", bgAlt: "#16161e", bgRaised: "#292e42", fg: "#c0caf5",
                fgDim: "#8b96bd", fgFaint: "#565f89", line: "#7aa2f7", lineDim: "#292e42",
                accent: "#7aa2f7", onAccent: "#1a1b26", critical: "#f7768e", amber: "#e0af68" }
        },
        {
            name: "PAPER", about: "light: ink on paper, for daylight",
            colors: { bg: "#f4f5f7", bgAlt: "#eceef1", bgRaised: "#ffffff", fg: "#1b1d21",
                fgDim: "#5c6168", fgFaint: "#9aa0a8", line: "#c3c8ce", lineDim: "#dfe3e7",
                accent: "#1b1d21", onAccent: "#f4f5f7", critical: "#b3261e", amber: "#b07d10" }
        },
        {
            name: "DRACULA", about: "dark violet with bright pink and cyan",
            colors: { bg: "#282a36", bgAlt: "#21222c", bgRaised: "#343746", fg: "#f8f8f2",
                fgDim: "#b7b9c5", fgFaint: "#6272a4", line: "#8be9fd", lineDim: "#44475a",
                accent: "#bd93f9", onAccent: "#282a36", critical: "#ff5555", amber: "#f1fa8c" }
        },
        {
            name: "SOLARIZED", about: "solarized dark: restrained blue and cyan",
            colors: { bg: "#002b36", bgAlt: "#073642", bgRaised: "#0b4652", fg: "#eee8d5",
                fgDim: "#93a1a1", fgFaint: "#586e75", line: "#2aa198", lineDim: "#164b56",
                accent: "#268bd2", onAccent: "#fdf6e3", critical: "#dc322f", amber: "#b58900" }
        }
    ]
    readonly property var names: packs.map(p => p.name)
    function pack(name) {
        const n = String(name).toUpperCase()
        return packs.find(p => p.name === n || p.name.replace(/\s+/g, "") === n.replace(/\s+/g, "")) || null
    }

    // ------------------------------------------------------------------ applying
    function apply(name) {
        const p = pack(name)
        if (!p) { status = "no such theme: " + name; return }
        const byId = {}
        for (const item of Settings.schema) byId[Settings.id(item)] = item
        for (const key in p.colors) {
            const item = byId["theme." + key]
            if (item) Settings.set(item, p.colors[key])
        }
        grounds(p.colors.surface, p.colors.panel)
        current = p.name
        status = p.name
        save()
        pushSoon()
    }
    // windows and bars stand on the palette's own ground: the last preset's stayed under the new ink (dark ink on a dark card)
    function grounds(surface, panel) {
        const ids = { surface: surface || Theme.bg, panel: panel || Theme.bg }
        for (const item of Settings.schema) if (item.target === "theme" && ids[item.key] !== undefined) Settings.set(item, String(ids[item.key]))
    }
    function next(step) {
        const i = names.indexOf(current)
        const n = names.length
        apply(names[((i < 0 ? -1 : i) + (step || 1) + n * 2) % n])
    }
    function fromWallpaper(path) {
        waitingWallpaper = true
        current = "WALLPAPER"
        save()
        // with no argument fall back to the one the wallpaper service knows about, and only
        // then to asking Plasma (whose config file lags behind by a while)
        Settings.importPalette("wallpaper", path || Wallpaper.current)
    }
    // one of KDE's colour schemes (zoria-helper palette --schemes lists them; TUNER → COLORS shows them all)
    property bool waitingScheme: false
    function fromKdeScheme(file, name) {
        waitingScheme = true
        current = "KDE " + String(name).toUpperCase()
        save()
        Settings.importPalette("scheme", file)
    }
    property bool waitingWallpaper: false
    // the side switch, flipped while the colours are the wallpaper's: taken again at once
    Connections {
        target: Config
        enabled: !Settings.remote          // the Settings application: the shell does it (services/Settings.qml)
        function onWallpaperThemeOppositeChanged() { if (root.current === "WALLPAPER" && Settings.captured && !root.waitingWallpaper) root.fromWallpaper() }
    }
    property bool wallpaperKdePending: false
    Connections {
        target: Settings
        function onPaletteImported(kind, source, count) {
            if (root.waitingScheme && kind === "scheme") {
                root.waitingScheme = false
                root.grounds()
                root.status = count + " colours from " + source
                root.pushSoon()
                return
            }
            if (!root.waitingWallpaper || kind !== "wallpaper") return
            root.waitingWallpaper = false
            root.grounds()
            root.status = count + " colours from " + source
            root.wallpaperKdePending = true
            root.pushSoon()
        }
        function onPaletteImportFailed(message) {
            if (root.waitingScheme) { root.waitingScheme = false; root.status = message; return }
            if (!root.waitingWallpaper) return
            root.waitingWallpaper = false
            root.status = message
        }
    }

    // ------------------------------------------------------------------ the rest of the system
    // Same colours in Plasma's apps, in alacritty and in fish — all user-level files.
    // The shell's colours when they are not the applied preset's (a colour pack, or the wallpaper's): GTK and Qt, the window
    // frame, the lock screen, the prompts and the login screen then take them too (the helper's tokens (assets/frames.json)
    // use_palette). Empty right after a whole preset, so its own hand-made toolkit colours come back.
    readonly property string palette: current === "" ? "" : JSON.stringify({
        bg: String(Theme.bg), bgAlt: String(Theme.bgAlt), bgRaised: String(Theme.bgRaised), surface: String(Theme.surface),
        fg: String(Theme.fg), fgDim: String(Theme.fgDim), fgFaint: String(Theme.fgFaint), line: String(Theme.line), lineDim: String(Theme.lineDim),
        accent: String(Theme.accent), onAccent: String(Theme.onAccent), critical: String(Theme.critical), amber: String(Theme.amber)
    })
    function push() {
        TerminalApps.look()
        if (Compositor.hyprland || Compositor.wayfire) Quickshell.execDetached([Quickshell.shellPath("bin/zoria-helper"), "apply", "theme", Config.presetName || current || Config.fastfetchProfile]   // the applied preset names the frame; a colour pack or fetch profile only when there is none
            .concat(palette !== "" ? ["--palette", palette] : []))
        else if (Compositor.nativeSession) Quickshell.execDetached([Quickshell.shellPath("bin/zoria-helper"), "labwc", "theme",
            Config.presetName || current || Config.fastfetchProfile, JSON.stringify({bg:String(Theme.bg), fg:String(Theme.fg), accent:String(Theme.accent), fgDim:String(Theme.fgDim), line:String(Theme.line)}), palette])
        if (pushProc.running) { pushPending = true; return }
        const args = ["sh", Quickshell.shellPath("scripts/theme-apply.sh")]
        if ((Compositor.hyprland || Compositor.wayfire) && Config.qtPreset !== "Follow desktop") args.push("--keep-qt")
        if (Config.themeToKde || wallpaperKdePending) args.push("--kde")
        wallpaperKdePending = false
        if (Config.themeToTerminal) args.push("--alacritty")
        if (Config.themeToShell) args.push("--fish")
        if (args.length === 2) return
        args.push("--name", current === "" ? "ZORIA" : "ZORIA " + current)
        args.push("--font", String(Theme.font))
        const c = {
            bg: String(Theme.bg), bgAlt: String(Theme.bgAlt), bgRaised: String(Theme.bgRaised),
            fg: String(Theme.fg), fgDim: String(Theme.fgDim), fgFaint: String(Theme.fgFaint),
            line: String(Theme.line), lineDim: String(Theme.lineDim),
            accent: String(Theme.accent), onAccent: String(Theme.onAccent),
            critical: String(Theme.critical), amber: String(Theme.amber)
        }
        for (const k in c) args.push("--" + k, c[k])
        const terminal = { bg: TerminalTheme.bg, fg: TerminalTheme.fg, accent: TerminalTheme.accent,
            critical: TerminalTheme.critical, amber: TerminalTheme.amber }
        for (const k in terminal) args.push("--terminal-" + k, String(terminal[k]))
        pushProc.command = args
        pushProc.running = true
    }
    property bool pushPending: false
    function pushSoon() { pushTimer.restart() }
    Timer { id: pushTimer; interval: 700; onTriggered: root.push() }
    Process {
        id: pushProc
        stdout: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim().split("\n").pop() }
        stderr: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim().split("\n").pop() }
        onExited: {
            if (!root.pushPending) return
            root.pushPending = false
            Qt.callLater(root.push)
        }
    }

    // one line from the launcher: "", "next", "prev", "<name>", "wallpaper", "push"
    function command(line) {
        const a = String(line || "").trim().toLowerCase()
        if (a === "" || a === "next") { next(1); return }
        if (a === "prev" || a === "previous") { next(-1); return }
        if (a === "wallpaper" || a === "wall") { fromWallpaper(); return }
        if (a === "push" || a === "sync") { push(); return }
        apply(a)
    }

    // ------------------------------------------------------------------ what is on
    function save() {
        if (file.loadedOnce) file.setText(JSON.stringify({ current: root.current }) + "\n")
        else saveLater.restart()
    }
    Timer { id: saveLater; interval: 1500; onTriggered: { file.loadedOnce = true; root.save() } }
    function waitForSave() { file.waitForJob() }
    FileView {
        id: file
        property bool loadedOnce: false
        path: Quickshell.statePath("theme.json")
        printErrors: false
        onLoaded: {
            try {
                root.current = (JSON.parse(file.text()) || {}).current || ""
            } catch (e) {}
            loadedOnce = true
        }
        onLoadFailed: loadedOnce = true
    }
}
