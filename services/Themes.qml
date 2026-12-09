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
        return { name: p.name, about: "Palette from " + p.name, colors: colors }
    })
    readonly property var packs: presetPacks.concat(extraPacks.filter(p => !presetPacks.some(s => s.name === p.name)))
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
            name: "ROSE PINE", about: "muted plum and gold, easy at night",
            colors: { bg: "#191724", bgAlt: "#1f1d2e", bgRaised: "#26233a", fg: "#e0def4",
                fgDim: "#908caa", fgFaint: "#6e6a86", line: "#c4a7e7", lineDim: "#26233a",
                accent: "#c4a7e7", onAccent: "#191724", critical: "#eb6f92", amber: "#f6c177" }
        },
        {
            name: "EVERFOREST", about: "green-grey forest, matte",
            colors: { bg: "#2d353b", bgAlt: "#343f44", bgRaised: "#3d484d", fg: "#d3c6aa",
                fgDim: "#a3ab96", fgFaint: "#7a8478", line: "#a7c080", lineDim: "#3d484d",
                accent: "#a7c080", onAccent: "#2d353b", critical: "#e67e80", amber: "#dbbc7f" }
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
            name: "KANAGAWA", about: "deep sumi ink with muted wave blue",
            colors: { bg: "#1f1f28", bgAlt: "#16161d", bgRaised: "#2a2a37", fg: "#dcd7ba",
                fgDim: "#a6a69c", fgFaint: "#727169", line: "#7e9cd8", lineDim: "#363646",
                accent: "#7e9cd8", onAccent: "#16161d", critical: "#e82424", amber: "#e6c384" }
        },
        {
            name: "SOLARIZED", about: "solarized dark: restrained blue and cyan",
            colors: { bg: "#002b36", bgAlt: "#073642", bgRaised: "#0b4652", fg: "#eee8d5",
                fgDim: "#93a1a1", fgFaint: "#586e75", line: "#2aa198", lineDim: "#164b56",
                accent: "#268bd2", onAccent: "#fdf6e3", critical: "#dc322f", amber: "#b58900" }
        },
        {
            name: "OXOCARBON", about: "carbon black with electric violet",
            colors: { bg: "#161616", bgAlt: "#262626", bgRaised: "#393939", fg: "#f2f4f8",
                fgDim: "#b6b8bb", fgFaint: "#6f6f6f", line: "#78a9ff", lineDim: "#393939",
                accent: "#be95ff", onAccent: "#161616", critical: "#ff7eb6", amber: "#f1c21b" }
        },
        {
            name: "AYU", about: "near-black blue with warm orange accents",
            colors: { bg: "#0b0e14", bgAlt: "#11151c", bgRaised: "#1b202a", fg: "#bfbdb6",
                fgDim: "#828594", fgFaint: "#565b66", line: "#59c2ff", lineDim: "#2d3440",
                accent: "#e6b450", onAccent: "#0b0e14", critical: "#f07178", amber: "#ffb454" }
        },
        {
            name: "LATTE", about: "catppuccin latte: soft light lavender",
            colors: { bg: "#eff1f5", bgAlt: "#e6e9ef", bgRaised: "#ffffff", fg: "#4c4f69",
                fgDim: "#6c6f85", fgFaint: "#9ca0b0", line: "#1e66f5", lineDim: "#ccd0da",
                accent: "#8839ef", onAccent: "#ffffff", critical: "#d20f39", amber: "#df8e1d" }
        },
        {
            name: "MAINFRAME GREEN", about: "mainframe phosphor: green text on deep black",
            colors: { bg: "#050805", bgAlt: "#091109", bgRaised: "#102010", fg: "#66ff66",
                fgDim: "#43b543", fgFaint: "#245f24", line: "#33dd66", lineDim: "#163c20",
                accent: "#8aff80", onAccent: "#031003", critical: "#ff5f56", amber: "#ffd75f" }
        },
        {
            name: "SLAB WORKSPACE", about: "graphite workstation: warm paper and precise black",
            colors: { bg: "#2b2b2b", bgAlt: "#3a3a3a", bgRaised: "#505050", fg: "#f1eee5",
                fgDim: "#b8b4aa", fgFaint: "#77736b", line: "#d7d2c7", lineDim: "#606060",
                accent: "#eeeeee", onAccent: "#161616", critical: "#c7473d", amber: "#d2a84a" }
        },
        {
            name: "VGA BLUE", about: "text mode: VGA blue, grey ink and cyan selection",
            colors: { bg: "#0000aa", bgAlt: "#000088", bgRaised: "#000066", fg: "#aaaaaa",
                fgDim: "#ffffff", fgFaint: "#5555ff", line: "#55ffff", lineDim: "#000055",
                accent: "#55ffff", onAccent: "#000000", critical: "#ff5555", amber: "#ffff55" }
        },
        {
            name: "PROGMAN", about: "early graphical desktop: teal field, silver chrome, navy selection",
            colors: { bg: "#008080", bgAlt: "#c0c0c0", bgRaised: "#dfdfdf", fg: "#000000",
                fgDim: "#404040", fgFaint: "#808080", line: "#ffffff", lineDim: "#808080",
                accent: "#000080", onAccent: "#ffffff", critical: "#800000", amber: "#808000" }
        },
        {
            name: "COBALT BENCH", about: "cobalt, orange, white and black",
            colors: { bg: "#0055aa", bgAlt: "#ffffff", bgRaised: "#ff8800", fg: "#000000",
                fgDim: "#333333", fgFaint: "#777777", line: "#ffffff", lineDim: "#0055aa",
                accent: "#ff8800", onAccent: "#000000", critical: "#cc0000", amber: "#ffbb00" }
        },
        {
            name: "PURPLE BASIC", about: "light blue on a purple-blue field",
            colors: { bg: "#40318d", bgAlt: "#352879", bgRaised: "#5145a8", fg: "#7869c4",
                fgDim: "#a59be3", fgFaint: "#5e50a6", line: "#7869c4", lineDim: "#2f2569",
                accent: "#a59be3", onAccent: "#241b57", critical: "#e65f5c", amber: "#d8b35a" }
        },
        {
            name: "GREEN SCREEN", about: "green phosphor monitor",
            colors: { bg: "#020702", bgAlt: "#061106", bgRaised: "#0b1c0b", fg: "#62ff62",
                fgDim: "#3dbb3d", fgFaint: "#1f681f", line: "#62ff62", lineDim: "#123d12",
                accent: "#a0ffa0", onAccent: "#001000", critical: "#ff6262", amber: "#ffd762" }
        },
        {
            name: "AURORA GLASS", about: "deep indigo glass with cyan and ultraviolet light",
            colors: { bg: "#0b1020", bgAlt: "#111a2e", bgRaised: "#1a2740", fg: "#edf5ff",
                fgDim: "#a1b5d1", fgFaint: "#5e7191", line: "#55d6ff", lineDim: "#263a5c",
                accent: "#9b7bff", onAccent: "#080d18", critical: "#ff5d8f", amber: "#ffc857" }
        },
        {
            name: "GRAPHITE FLOW", about: "neutral product UI: graphite surfaces and a teal accent",
            colors: { bg: "#17181a", bgAlt: "#1e2023", bgRaised: "#25282c", fg: "#eceff3",
                fgDim: "#9aa3ae", fgFaint: "#5d6570", line: "#3a3f46", lineDim: "#2e3238",
                accent: "#2dd4bf", onAccent: "#04201c", critical: "#f87171", amber: "#fbbf24" }
        },
        {
            name: "POLAR", about: "bright cool canvas with arctic blue and clean contrast",
            colors: { bg: "#f3f7fb", bgAlt: "#e8eff7", bgRaised: "#ffffff", fg: "#172033",
                fgDim: "#58677d", fgFaint: "#96a5b9", line: "#2f7df4", lineDim: "#cbd8e7",
                accent: "#216de0", onAccent: "#ffffff", critical: "#d93f5b", amber: "#b87800" }
        },
        {
            name: "OLED PULSE", about: "true black, electric mint and minimal luminous edges",
            colors: { bg: "#000000", bgAlt: "#080b0d", bgRaised: "#101619", fg: "#effffc",
                fgDim: "#91aaa6", fgFaint: "#40514f", line: "#38f2c4", lineDim: "#173b33",
                accent: "#38f2c4", onAccent: "#00130e", critical: "#ff4d6d", amber: "#ffd166" }
        },
        {
            name: "SAGE", about: "soft mineral green with warm neutral surfaces",
            colors: { bg: "#151a18", bgAlt: "#1d2421", bgRaised: "#28302c", fg: "#eef3ef",
                fgDim: "#abb8af", fgFaint: "#68766d", line: "#91c8a5", lineDim: "#39463f",
                accent: "#a3d9b1", onAccent: "#102016", critical: "#e66f7d", amber: "#e2bd72" }
        },
        {
            name: "BLACK/RED", about: "near-black workstation with red accents",
            colors: { bg: "#050505", bgAlt: "#0b0b0b", bgRaised: "#151010", fg: "#dedede",
                fgDim: "#999292", fgFaint: "#554848", line: "#a3131d", lineDim: "#35080c",
                accent: "#d3202d", onAccent: "#ffffff", critical: "#ff3344", amber: "#e0642c" }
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
        current = p.name
        status = p.name
        save()
        pushSoon()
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
    // one of KDE's colour schemes (revish-helper palette --schemes lists them; TUNER → COLORS shows them all)
    property bool waitingScheme: false
    function fromKdeScheme(file, name) {
        waitingScheme = true
        current = "KDE " + String(name).toUpperCase()
        save()
        Settings.importPalette("scheme", file)
    }
    property bool waitingWallpaper: false
    property bool wallpaperKdePending: false
    Connections {
        target: Settings
        function onPaletteImported(kind, source, count) {
            if (root.waitingScheme && kind === "scheme") {
                root.waitingScheme = false
                root.status = count + " colours from " + source
                root.pushSoon()
                return
            }
            if (!root.waitingWallpaper || kind !== "wallpaper") return
            root.waitingWallpaper = false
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
        if (Compositor.hyprland || Compositor.wayfire) Quickshell.execDetached([Quickshell.shellPath("bin/revish-helper"), "apply", "theme", Config.presetName || current || Config.fastfetchProfile]   // the applied preset names the frame; a colour pack or fetch profile only when there is none
            .concat(palette !== "" ? ["--palette", palette] : []))
        else if (Compositor.nativeSession) Quickshell.execDetached([Quickshell.shellPath("bin/revish-helper"), "labwc", "theme",
            Config.presetName || current || Config.fastfetchProfile, JSON.stringify({bg:String(Theme.bg), fg:String(Theme.fg), accent:String(Theme.accent), fgDim:String(Theme.fgDim), line:String(Theme.line)}), palette])
        if (pushProc.running) { pushPending = true; return }
        const args = ["sh", Quickshell.shellPath("scripts/theme-apply.sh")]
        if (Config.themeToKde || wallpaperKdePending) args.push("--kde")
        wallpaperKdePending = false
        if (Config.themeToTerminal) args.push("--alacritty")
        if (Config.themeToShell) args.push("--fish")
        if (args.length === 2) return
        args.push("--name", current === "" ? "ReviSH" : "ReviSH " + current)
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
