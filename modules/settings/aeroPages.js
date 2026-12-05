.pragma library

// Navigation belongs to this desktop, not to the shared settings schema.
var names = {
    "AERO HOME": "Control Panel Home", PRESETS: "Personalization",
    LOOK: "Window appearance", COLORS: "Window color", TYPE: "Fonts",
    THEMES: "Application themes", AMBIENCE: "Desktop effects", BAR: "Taskbar",
    DOCK: "Dock", WORKSPACES: "Workspaces", WALLPAPER: "Desktop background",
    NETWORK: "Network and Internet", SOUND: "Sound", BLUETOOTH: "Bluetooth devices",
    DISPLAYS: "Display", POWER: "Power Options", WINDOWS: "Window behavior",
    SESSION: "Startup and session", TIME: "Date and Time", LANGUAGE: "Region and Language",
    ACCESSIBILITY: "Ease of Access", "DEFAULT APPS": "Default Programs", INPUT: "Keyboard and Mouse",
    BEHAVIOUR: "Desktop behavior", LOCK: "Lock screen", CAPTURE: "Screen capture",
    PATHS: "Personal folders", GLOAM: "Media player", NOX: "Local agent", STRATA: "Day journal", LOCKET: "Passwords and keys", COMMANDS: "Commands",
    PLUGINS: "Desktop extensions", SHORTCUTS: "Keyboard shortcuts",
    "UI SOUNDS": "Interface sounds"
}
var categories = [
    ["POWER", "LOCK", "WINDOWS", "SESSION", "BEHAVIOUR"],
    ["NETWORK", "BLUETOOTH"],
    ["DISPLAYS", "SOUND", "UI SOUNDS", "INPUT", "ACCESSIBILITY", "SHORTCUTS"],
    ["PRESETS", "WALLPAPER", "COLORS", "TYPE", "LOOK", "THEMES", "AMBIENCE", "BAR", "DOCK", "WORKSPACES"],
    ["DEFAULT APPS", "PLUGINS", "PATHS", "COMMANDS", "CAPTURE", "GLOAM", "NOX", "STRATA", "LOCKET"],
    ["TIME", "LANGUAGE"]
]
function title(key) { return names[key] || key }
function related(key) {
    var pages = ["PRESETS", "SHORTCUTS"]
    for (var i = 0; i < categories.length; ++i)
        if (categories[i].indexOf(key) >= 0) { pages = categories[i]; break }
    return ["AERO HOME"].concat(pages).map(function(page) {
        return { label: title(page), group: page, header: true }
    })
}
