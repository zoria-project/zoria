.pragma library

// How the settings window lays out the shared schema (services/Settings.qml) outside the CIRRUS Control Panel, which
// has its own map (aeroPages.js). The page keys are the schema's groups; nothing here changes what a setting does.

// The sidebar, top to bottom. The first category has no heading. Ctrl+1..6 open the first page of each category.
var categories = [
    { title: "", groups: ["PRESETS", "PARTS", "MY CHANGES"] },
    { title: "Appearance", groups: ["LOOK", "COLORS", "ICONS", "TYPE", "THEMES", "WALLPAPER", "AMBIENCE"] },
    { title: "Desktop", groups: ["BAR", "DOCK", "WORKSPACES", "CONTROL", "WINDOWS", "BEHAVIOUR", "LOCK"] },
    { title: "Devices", groups: ["NETWORK", "BLUETOOTH", "SOUND", "DISPLAYS", "POWER", "INPUT"] },
    { title: "System", groups: ["SHORTCUTS", "SESSION", "ALERTS", "TIME", "LANGUAGE", "ACCESSIBILITY", "DEFAULT APPS", "PERMISSIONS", "CAPTURE"] },
    { title: "Apps", groups: ["PANELS", "TERMINAL APPS", "PATHS", "NOX", "STRATA", "LOCKET", "RAVEN", "COMMANDS", "PLUGINS"] }
]

// Pages that show something of their own besides (or instead of) rows, so they are listed even with no rows.
var special = ["PANELS", "PRESETS", "PARTS", "MY CHANGES", "THEMES", "WALLPAPER", "COLORS", "NETWORK", "BLUETOOTH", "SOUND",
    "DISPLAYS", "SHORTCUTS", "COMMANDS", "PLUGINS", "DEFAULT APPS", "PERMISSIONS", "TERMINAL APPS", "ICONS"]

// Material Design glyphs (Nerd Font code points).
var pages = {
    "ALERTS": { title: "Critical warnings", icon: 0xF0026, about: "What turns the bar's warning red and pins a card until you acknowledge it" },
    "PRESETS": { title: "Presets", icon: 0xF08B5, about: "Whole looks: colours, shapes, bar, dock and effects in one go" },
    "PARTS": { title: "Mix and match", icon: 0xF0558, about: "Take each part of the look from a different preset" },
    "MY CHANGES": { title: "My changes", icon: 0xF02DA, about: "Everything you set that differs from the preset" },
    "LOOK": { title: "Look", icon: 0xF027C, about: "How shell surfaces are built: style, transparency, shape, shadow and motion",
        sections: [
            { title: "Style", keys: ["uiScale", "frameScale", "surfaceStyle", "checkerTrim", "iconStyle", "presetIcons", "iconTheme", "shellIconTheme", "meterStyle"] },
            { title: "Transparency", keys: ["opacityBar", "opacityDock", "opacityPanel", "opacityOverlay", "scrim"] },
            { title: "Shape", keys: ["radius", "border", "gap", "pad"] },
            { title: "Shadow", keys: ["shadow", "shadowBlur", "shadowDy", "shadowColor"] },
            { title: "Corner marks", keys: ["brackets", "bracket", "bracketThickness"] },
            { title: "Motion", keys: ["motionStyle", "anim"] }
        ] },
    "COLORS": { title: "Colours", icon: 0xF03D8, about: "The palette every shell surface is drawn with",
        sections: [
            { title: "Surfaces", keys: ["bg", "bgAlt", "bgRaised", "surface", "desktop"] },
            { title: "Text", keys: ["fg", "fgDim", "fgFaint"] },
            { title: "Lines", keys: ["line", "lineDim"] },
            { title: "Accents", keys: ["accent", "onAccent", "amber", "critical"] }
        ] },
    "TYPE": { title: "Fonts", icon: 0xF06D6, about: "Typefaces and sizes of the shell's text",
        sections: [
            { title: "Families", keys: ["font", "fontDisplay", "terminalFont"] },
            { title: "Sizes", keys: ["fontSmall", "fontNormal", "fontLarge", "fontClock"] }
        ] },
    "THEMES": { title: "Themes", icon: 0xF050E, about: "Colour packs, and which applications follow them",
        sections: [
            { title: "Application presets", keys: ["qtPreset", "gtkPreset"] },
            { title: "Applications that follow the theme", keys: ["themeToKde", "themeToTerminal", "themeToShell", "themeToZed"] },
            { title: "Terminal", keys: ["terminalPalette"] }
        ] },
    "WALLPAPER": { title: "Wallpaper", icon: 0xF0976, about: "The picture behind everything" },
    "AMBIENCE": { title: "Effects", icon: 0xF0068, about: "Atmosphere layered over the desktop",
        sections: [
            { title: "Screen", keys: ["crtEffects", "scanlineOpacity", "grainOpacity"] },
            { title: "Text", keys: ["typewriter", "typewriterSpeed", "decrypt", "decryptSpeed"] },
            { title: "When idle", keys: ["idleFadeSeconds"] },
            { title: "Audio visualizer", keys: ["visualizer", "visualizerDesktop", "visualizerSize", "visualizerStyle"] }
        ] },
    "BAR": { title: "Bar", icon: 0xF06FB, about: "The panel along a screen edge: where it sits and what it holds",
        sections: [
            { title: "Layout", keys: ["desktopLayout", "barStyle", "barPosition", "barHeight", "barMargin"] },
            { title: "Contents", keys: ["barModules", "barLabelStyle", "launcherDot", "statusLeds"] },
            { title: "Tasks", keys: ["panelIconSize", "panelTaskLabels"] },
            { title: "Clock", keys: ["clockFormat", "clockDateFormat"] },
            { title: "Now playing", keys: ["mediaPosition", "mediaSpectrumPosition", "mediaTitleLimit"] }
        ] },
    "DOCK": { title: "Dock and launcher", icon: 0xF10A9, about: "The row of applications, and the menu that starts them",
        sections: [
            { title: "Dock", keys: ["dockStyle", "dockVisibility", "dockHideDelay", "dockLayer", "dockPerDesktop", "dockRunning", "dockLabels"] },
            { title: "Dock icons", keys: ["dockIconSize", "dockHoverScale", "dockBounce"] },
            { title: "Pinned applications", keys: ["dockPins", "dockPinsPerWorkspace"] },
            { title: "Launcher", keys: ["launcherStyle", "launcherCorner", "launcherWidth", "launcherHeight", "launcherWideWidth", "launcherWideHeight", "launcherResults", "launcherScan", "launcherScanShows"] }
        ] },
    "WORKSPACES": { title: "Workspaces", icon: 0xF11D9, about: "How many there are, what they are called and how the switcher draws them",
        sections: [
            { title: "Desktop icons", keys: ["desktopIconsOn", "desktopIconLabels", "desktopIconSize", "desktopIconSide", "desktopIconItems"] },
            { title: "Workspaces", keys: ["desktops", "workspaceNames"] },
            { title: "Groups", keys: ["workspaceGroupSize", "workspaceGroupNames", "workspaceColumns"] },
            { title: "Switcher", keys: ["workspaceCellSize", "workspaceRadius", "workspaceBorder", "workspaceGap"] }
        ] },
    "CONTROL": { title: "Control centre", icon: 0xF1542, about: "The panel of quick toggles and system vitals",
        sections: [{ title: "", keys: ["controlStyle", "controlScan"] }, { title: "Media", keys: ["mediaBrowsers"] }] },
    "WINDOWS": { title: "Windows", icon: 0xF05B2, about: "Focus, placement and snapping of application windows" },
    "BEHAVIOUR": { title: "Behaviour", icon: 0xF0CFD, about: "Notifications, window management, the screensaver and other habits of the shell",
        sections: [
            { title: "Notifications", keys: ["notificationStyle", "notifTimeout", "notifMaxPopups", "notifHistoryMax", "notifMuted", "notificationColorImages", "notificationScrollable", "sonarNewHosts", "netAlertMbps", "supportNote"] },
            { title: "Windows", keys: ["hyprLayout", "hyprGapsIn", "hyprGapsOut", "hyprBlur", "hyprAnimations", "hyprFollowMouse",
                "wfTiling", "wfAnimations", "wfWobbly", "wfFollowFocus", "switcherStyle"] },
            { title: "Desktop", keys: ["desktopMenuItems", "desktopMiddleWindows", "desktopHints", "reducedMotion", "wallpaperDetails"] },
            { title: "Calendars", keys: ["calendarSources", "calendarSync"] },
            { title: "Desktop snow", keys: ["snowMode", "snowDensity", "snowCat"] },
            { title: "Desktop rabbit", keys: ["desktopHare", "hareName", "hareHead", "hareBody", "hareDye", "hareDresses", "hareSide", "hareSize"] },
            { title: "Media and on-screen display", keys: ["osdEnabled", "mediaColorArt", "mediaScrollText"] },
            { title: "Screensaver", keys: ["screensaverMinutes", "screensaverStyle", "screensaverText"] },
            { title: "System", keys: ["nightTemperature", "sleepLockLid", "timerKeepAwake", "clipboardPersist", "downloadParallel", "adminEmbeddedTerminal"] }
        ] },
    "LOCK": { title: "Lock screen", icon: 0xF0341, about: "Lock timing, screen contents and the SDDM login theme",
        sections: [
            { title: "Locking", keys: ["autoLock", "lockTimeout", "lockOnResume"] },
            { title: "On the lock screen", keys: ["lockFollowTheme", "lockShowMedia", "lockShowBattery", "lockShowNotifCount", "lockShowLayout"] }
        ] },
    "ICONS": { title: "Icons", icon: 0xF0766, about: "The icon theme, picked by what it looks like; one click sets it for the desktop and the shell" },
    "NETWORK": { title: "Network", icon: 0xF05A9, about: "Wi-Fi, wired connections and VPN" },
    "BLUETOOTH": { title: "Bluetooth", icon: 0xF00AF, about: "Pair and connect wireless devices" },
    "SOUND": { title: "Sound", icon: 0xF057E, about: "Output and input devices and their volume" },
    "DISPLAYS": { title: "Displays", icon: 0xF0379, about: "Resolution, scale, arrangement and night light" },
    "POWER": { title: "Power", icon: 0xF0425, about: "Power profile and when the machine sleeps" },
    "INPUT": { title: "Keyboard and mouse", icon: 0xF097B, about: "Layouts, key repeat and the pointer",
        sections: [
            { title: "Keyboard", keys: ["layouts", "variants", "switchKey", "repeatDelay", "repeatRate", "numlock", "metaKey"] },
            { title: "Mouse and pointer", keys: ["pointerSpeed", "mouseAccel", "scrollSpeed", "naturalScroll", "cursorTheme", "cursorSize", "doubleClick"] },
            { title: "Touchpad", keys: ["gestures", "gestureFingers", "gestureUp", "gestureDown", "gesturePinchIn", "gesturePinchOut"] }
        ] },
    "SHORTCUTS": { title: "Shortcuts", icon: 0xF09FA, about: "Your own global key bindings" },
    "SESSION": { title: "Session", icon: 0xF0009, about: "What happens when you log in",
        sections: [
            { title: "CART, the couch screen", keys: ["cartAtStart", "cartPadGuide", "cartMusicKeeps"] }
        ] },
    "TIME": { title: "Date and time", icon: 0xF0150, about: "Time zone and clock synchronisation" },
    "LANGUAGE": { title: "Language", icon: 0xF05CA, about: "Regional formats and locale" },
    "ACCESSIBILITY": { title: "Accessibility", icon: 0xF02E6, about: "Keyboard aids and visual cues" },
    "DEFAULT APPS": { title: "Default apps", icon: 0xF03CB, about: "Which application opens links, mail, folders and files, and which terminal: picked from what is installed" },
    "TERMINAL APPS": { title: "Terminal apps", icon: 0xF018D, about: "Terminal programs as applications of their own, in this preset's look" },
    "PERMISSIONS": { title: "Permissions", icon: 0xF0483, about: "What apps were allowed or denied: pictures of the screen, the camera, your location and the like" },
    "CAPTURE": { title: "Screenshots and recording", icon: 0xF0E51, about: "Where captures go and how they are made",
        sections: [
            { title: "Screenshots", keys: ["screenshotDir", "screenshotText"] },
            { title: "Screen recording", keys: ["recordDir", "recordFps", "recordAudio"] },
            { title: "Animated GIF", keys: ["gifWidth", "gifFps"] }
        ] },
    "PATHS": { title: "Apps and folders", icon: 0xF0256, about: "The applications and folders the shell opens",
        sections: [
            { title: "Commands (chosen in Default apps; here only for one that is in no menu)", keys: ["terminal", "fileManager"] },
            { title: "Folders", keys: ["notesDir", "downloadDir"] }
        ] },
    "STRATA": { title: "STRATA", icon: 0xF00ED, about: "The day journal: what it keeps of your day, and where your own words go" },
    "LOCKET": { title: "LOCKET", icon: 0xF0306, about: "The launcher's * search: how long a copied password stays. The program has its own settings, in its window" },
    "NOX": { title: "NOX", icon: 0xF011B, about: "The local agent: where its model runs and the folder it works in" },
    "PANELS": { title: "Panels", icon: 0xF0A1D, about: "Which panels the shell offers, their order, and which stay in the tray" },
    "RAVEN": { title: "RAVEN", icon: 0xF0A79, about: "Files between your computers on one network: nothing leaves it, nothing arrives unasked" },
    "COMMANDS": { title: "Commands", icon: 0xF07B7, about: "Your own command blocks in the control centre" },
    "PLUGINS": { title: "Plugins", icon: 0xF0A66, about: "Extensions for the shell" }
}

function title(group) { return pages[group] ? pages[group].title : group.charAt(0) + group.slice(1).toLowerCase() }
function about(group) { return pages[group] ? pages[group].about : "" }
function icon(group) { return pages[group] ? String.fromCodePoint(pages[group].icon) : "" }
function allGroups() {
    var out = []
    for (var i = 0; i < categories.length; i++) out = out.concat(categories[i].groups)
    return out
}

// Settings that came with one preset carry its name (introducedBy); a few older ones only say it in their label.
var presetByKey = {
    aeroGloss: "CIRRUS", aeroGlowTint: "CIRRUS", aeroStartOrb: "CIRRUS"
}
function presetOf(item) {
    var p = item.introducedBy || presetByKey[item.key] || ""
    return p === "PARTS" ? "" : p
}

// Plain titles for the labels that name an implementation rather than what you see.
var titles = {
    surfaceStyle: "Surface style", iconStyle: "Application icons", presetIcons: "Icons in one-colour presets", meterStyle: "Meters and sliders", motionStyle: "Motion style",
    scrim: "Dim behind overlays", brackets: "Corner marks", bracket: "Corner mark length", bracketThickness: "Corner mark thickness",
    anim: "Animation duration", desktopLayout: "Arrangement", barPosition: "Screen edge", barStyle: "Bar style",
    barLabelStyle: "Status labels", panelIconSize: "Task icon size", panelTaskLabels: "Task display", barModules: "Modules",
    dockVisibility: "Visibility", dockLayer: "Layer", dockStyle: "Dock style", dockPerDesktop: "Only this workspace's windows",
    dockRunning: "Show running applications", dockPins: "Pinned applications", mediaBrowsers: "Browsers as media players", dockPinsPerWorkspace: "Separate pins on each workspace", dockHideDelay: "Hide delay",
    dockIconSize: "Icon size", dockHoverScale: "Hover scale", dockBounce: "Launch bounce",
    launcherResults: "Run history size", launcherCorner: "Launcher position",
    notificationStyle: "Notification style", idleFadeSeconds: "Fade the shell when idle", controlStyle: "Layout",
    desktops: "Number of workspaces", workspaceNames: "Workspace names", workspaceCellSize: "Cell size",
    workspaceRadius: "Corner radius", workspaceBorder: "Frame thickness", workspaceGap: "Spacing",
    fontSmall: "Small text", fontNormal: "Normal text", fontLarge: "Large text", fontClock: "Clock",
    font: "Interface font", fontDisplay: "Display font", terminalFont: "Monospace font",
    bg: "Background", bgAlt: "Alternate background", bgRaised: "Raised background", fg: "Text", fgDim: "Dimmed text",
    fgFaint: "Faint text", line: "Frame", lineDim: "Separator", critical: "Critical", amber: "Warning",
    accent: "Accent", onAccent: "Text on accent", surface: "Windows and cards", desktop: "Empty desktop",
    qtPreset: "Qt and KDE", gtkPreset: "GTK 3 and 4",
    themeToKde: "KDE applications", themeToTerminal: "Alacritty", themeToShell: "fish", themeToZed: "Zed",
    terminalPalette: "Terminal palette", wallpaperTheme: "New wallpaper, new palette", wallpaperThemeOpposite: "Contrast side",
    wallpaperDir: "Wallpaper folder", adminEmbeddedTerminal: "Built-in terminal for admin tasks",
    cartAtStart: "Start in CART", cartPadGuide: "Guide button opens CART",
    cartMusicKeeps: "Music keeps playing after CART"
}

// One line under the title where the label alone does not say enough.
var notes = {
    surfaceStyle: "How panels and cards are built: glass, flat, bevel and so on",
    iconStyle: "Theme: the icon theme as it is. The others redraw icons in the shell's own style",
    presetIcons: "GHOST and its variants draw every icon in their ink. Colour icons keep the icon theme's colours; System icons also follow the desktop's icon theme",
    meterStyle: "How volume, brightness and other levels are drawn",
    desktopLayout: "A panel and a dock, a panel alone, or a slim bar",
    barLabelStyle: "Words or Nerd Font glyphs for the status modules",
    dockVisibility: "Autohide: shows at the edge. Dodge: hides when a window covers it",
    dockPerDesktop: "A minimised window is always listed. On labwc the shell learns each window's workspace as you use it",
    dockRunning: "Besides the pinned ones",
    dockPins: "Desktop file names, separated by commas",
    mediaBrowsers: "Off: only real players (LACQUER, mpv and the like) show in the bar, here and under the media keys. On: a tab that plays counts too",
    dockPinsPerWorkspace: "Pin from the dock's menu; a workspace with no pins of its own shows the shared ones",
    dockLayer: "Bottom: windows can cover it",
    launcherWideWidth: "Size of the wide palette launcher", launcherWideHeight: "Size of the wide palette launcher",
    qtPreset: "Dolphin, Kate and other Qt apps", gtkPreset: "Nemo and other GTK apps. Reopen to refresh.",
    themeToKde: "Colour scheme of Qt and KDE applications", themeToTerminal: "Its colours follow the theme",
    themeToShell: "Prompt and syntax colours", themeToZed: "Only in this session",
    terminalPalette: "Auto: the one that comes with the preset",
    wallpaperDetails: "Candlelight, server LEDs and neon signs. Pauses on battery, fullscreen, lock or reduced motion.",
    snowMode: "Winter runs December through February. Pauses on battery, lock, fullscreen or reduced motion.",
    desktopHare: "It lives in a burrow under the desktop. Click it to look in, stroke it with the pointer, drag it elsewhere, double-click the bare desktop to call it",
    hareDresses: "Where you chose nothing: headphones for music, a nightcap to sleep, a lamp to dig, a scarf in winter, glasses after midnight",
    hareDye: "Its scarf, jumper, beret, cloak and hood; own: as they were sewn",
    hareName: "Leave it empty for no name; the burrow can change it too",
    wallpaperTheme: "Derive the colours from each new wallpaper",
    wallpaperThemeOpposite: "Colours from the wallpaper take the other side: light panels on a dark picture, dark on a light one",
    idleFadeSeconds: "0 never fades",
    scrim: "#AARRGGBB", shadowColor: "#AARRGGBB",
    workspaceNames: "Separated by commas",
    reducedMotion: "Fewer and shorter animations everywhere",
    cartAtStart: "The session opens on the couch screen, for a gamepad and a television; leaving it reaches the desktop",
    cartPadGuide: "From the desktop, the guide button (the logo in the middle of the pad) opens CART",
    cartMusicKeeps: "The music CART plays goes on when you leave it; the bar, the media keys and playerctl steer it",
    uiScale: "Scales the bar, dock, launcher, panels and text independently of screen resolution",
    frameScale: "Scales window title bars, frame buttons and borders across open windows",
    adminEmbeddedTerminal: "Run admin commands in the shell instead of an external terminal",
    metaKey: "What a press of the Meta key on its own opens",
    switchKey: "The keys that cycle keyboard layouts",
    layouts: "For example pl,us", variants: "For example ,dvorak",
    clockFormat: "For example HH:mm", clockDateFormat: "For example ddd dd MMM; empty hides it"
}

// How a choice's value reads; plain words are only capitalised, anything else (grp:alt_shift_toggle) stays as it is.
// Several values are internal ids named after the system a look comes from; what the user reads never names a third-party
// product (PRESETS 0.10), so those read as what they look like, or as the preset that brought them ("key.value"
// wins over "value": the same id means different things in different settings).
var optionNames = {
    "launcherScanShows.icon": "The program's icon", "launcherScanShows.portrait": "Your portrait", "launcherScanShows.portrait-first": "Your portrait, then the icon",
    "presetIcons.preset": "As the preset says", "presetIcons.icons": "Colour icons", "presetIcons.system": "System icons",
    hud: "HUD", ascii: "ASCII", "panel+dock": "Panel and dock",
    taskstrip: "Task strip", frontpanel: "Front panel",
    "auto-copy-safe": "Auto (copy, safe)", "auto-safe": "Auto (safe)", "vaapi-copy": "VA-API (copy)",
    "nvdec-copy,vaapi-copy,no": "NVDEC, then VA-API, then none", no: "None", "double-rule": "Double rule",
    "barStyle.attache": "ATTACHE bottom panel", "launcherStyle.attache": "ATTACHE compact menu",
    "barStyle.plasma": "Floating panel", "barStyle.deskpanel": "Front panel of tiles", "barStyle.workbench": "Screen title bar",
    "dockStyle.nextstep": "Tile column",
    "fileManager.zoria-files": "INDEX (the shell's own)", "fileManager.system": "The system's default",
    "switchKey.none": "No key", "switchKey.grp:alt_shift_toggle": "Alt + Shift", "switchKey.grp:ctrl_shift_toggle": "Ctrl + Shift",
    "switchKey.grp:win_space_toggle": "Super + Space", "switchKey.grp:caps_toggle": "Caps Lock", "switchKey.grp:alt_caps_toggle": "Alt + Caps Lock",
    "launcherStyle.menu": "Menu with categories", "launcherStyle.grid": "Full-screen grid", "launcherStyle.two-pane": "Glass two-pane menu",
    "launcherStyle.columns": "Column browser", "launcherStyle.cascade": "Plain cascading menu", "launcherStyle.palette": "Palette (a field and a list)", "launcherStyle.looking-glass": "One cascading column", "launcherStyle.descent": "Cascading column with a trace", "launcherStyle.deck": "Deck with an inspector",
    "terminalPalette.rio": "Brass", "terminalPalette.tahoe": "Porcelain dark", "terminalPalette.tahoe-light": "Porcelain light",
    "terminalPalette.nextstep": "Slab workspace", "terminalPalette.bsd": "Black/red",
    "frameVariant.Sky": "Dawn", "frameVariant.Twilight": "Dusk", "frameVariant.Sea": "Tide", "frameVariant.Leaf": "Moss",
    "frameVariant.Lime": "Citrus", "frameVariant.Pumpkin": "Ember", "frameVariant.Blush": "Rose", "frameVariant.Violet": "Iris",
    "frameVariant.Slate": "Flint", "frameVariant.Frost": "Rime",
    "notificationStyle.motif": "Message bar",
    "metaKey.plasma": "Plasma's launcher"
}
function option(o, key) {
    var s = String(o)
    if (key && optionNames[key + "." + s]) return optionNames[key + "." + s]
    if (optionNames[s]) return optionNames[s]
    return s === "" ? "—" : /^[a-z][a-z-]*$/.test(s) ? sentence(s.replace(/-/g, " ")) : s
}

var units = ["ms", "px", "s", "K", "/s", "Mb/s", "minutes", "seconds", "columns", "fps"]

function sentence(text) { return text ? text.charAt(0).toUpperCase() + text.slice(1) : text }

// label "dock hide delay (ms)" -> { title: "Dock hide delay", note: "", unit: "ms" }
function describe(item) {
    var label = String(item.label || item.key)
    var title = label, note = "", unit = ""
    var m = /^(.*?)\s*\(([^()]*)\)\s*$/.exec(label)
    if (m) {
        title = m[1]
        var parts = m[2].split(/\s*[;,]\s*/)
        if (units.indexOf(parts[0]) >= 0) unit = parts.shift()
        note = parts.join(", ")
    }
    if (note === "~/…") note = "A folder in your home"
    if (titles[item.key]) title = titles[item.key]
    if (notes[item.key]) note = notes[item.key]
    return { title: sentence(title), note: sentence(note), unit: unit }
}

function searchText(item) {
    var d = describe(item)
    return [item.label, item.key, item.group, title(item.group), d.title, d.note, presetOf(item)].join(" ").toLowerCase()
}

// [{ title, items, extra }] for one page's visible items. Items listed in the page's sections come first, in that
// order; the rest follow under "Other"; settings that came with a preset other than `current` close the page, folded.
function sectionsOf(group, items, current) {
    var page = pages[group] || {}
    var defs = page.sections || []
    var placed = {}, out = []
    for (var i = 0; i < defs.length; i++) {
        var list = []
        for (var k = 0; k < defs[i].keys.length; k++) {
            var it = items.find(function (x) { return x.key === defs[i].keys[k] })
            if (it) { list.push(it); placed[it.key] = true }
        }
        if (list.length) out.push({ title: defs[i].title, items: list, extra: false })
    }
    var rest = [], extras = []
    for (var j = 0; j < items.length; j++) {
        if (placed[items[j].key]) continue
        var p = presetOf(items[j])
        if (p !== "" && p !== current) extras.push(items[j])
        else rest.push(items[j])
    }
    if (rest.length) out.push({ title: out.length ? "Other" : "", items: rest, extra: false })
    if (extras.length) out.push({ title: "From other presets", items: extras, extra: true })
    return out
}
