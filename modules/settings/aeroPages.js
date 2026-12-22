.pragma library

// Navigation belongs to this desktop, not to the shared settings schema.
var names = {
    "AERO HOME": "Settings Home", PRESETS: "Looks",
    LOOK: "Window appearance", COLORS: "Window color", TYPE: "Fonts",
    THEMES: "Application themes", AMBIENCE: "Desktop effects", BAR: "Taskbar",
    DOCK: "Dock", WORKSPACES: "Workspaces", WALLPAPER: "Desktop background",
    NETWORK: "Network", SOUND: "Sound", BLUETOOTH: "Bluetooth devices",
    DISPLAYS: "Display", POWER: "Power", WINDOWS: "Window behavior",
    SESSION: "Startup and session", TIME: "Date and Time", LANGUAGE: "Region and Language",
    ACCESSIBILITY: "Accessibility", "DEFAULT APPS": "Default Apps", PERMISSIONS: "App permissions", "TERMINAL APPS": "Terminal apps", INPUT: "Keyboard and Mouse",
    BEHAVIOUR: "Desktop behavior", LOCK: "Lock screen", CAPTURE: "Screen capture",
    PATHS: "Personal folders", NOX: "Local agent", STRATA: "Day journal", LOCKET: "Passwords and keys", COMMANDS: "Commands",
    PLUGINS: "Desktop extensions", SHORTCUTS: "Keyboard shortcuts"
}
var categories = [
    ["POWER", "LOCK", "WINDOWS", "SESSION", "BEHAVIOUR"],
    ["NETWORK", "BLUETOOTH"],
    ["DISPLAYS", "SOUND", "INPUT", "ACCESSIBILITY", "SHORTCUTS"],
    ["PRESETS", "WALLPAPER", "COLORS", "TYPE", "LOOK", "THEMES", "AMBIENCE", "BAR", "DOCK", "WORKSPACES"],
    ["DEFAULT APPS", "PERMISSIONS", "TERMINAL APPS", "PLUGINS", "PATHS", "COMMANDS", "CAPTURE", "NOX", "STRATA", "LOCKET"],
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
