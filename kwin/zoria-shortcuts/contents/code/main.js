// ZORIA global shortcuts.
//
// Registered inside KWin (the component that owns global shortcuts on Plasma 6 Wayland),
// so they show up — and can be rebound — in System Settings → Shortcuts → KWin.
// KWin scripts cannot start programs, so each shortcut sends a harmless D-Bus call
// (NameHasOwner "re.v1.<action>") that the shell picks up with dbus-monitor
// (services/Hotkeys.qml).
function send(action) {
    callDBus("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
             "NameHasOwner", "re.v1." + action);
}

var binds = [
    ["zoria-launcher",    "ZORIA: Launcher",                      "Meta",         "launcher"],
    ["zoria-admin",       "ZORIA: Admin panel",                   "Meta+Esc",     "admin"],
    ["zoria-control",     "ZORIA: Control center",                "Meta+N",       "control"],
    ["zoria-media",       "ZORIA: Media",                         "Meta+M",       "media"],
    ["zoria-clipboard",   "ZORIA: Clipboard history",             "Meta+Shift+V", "clipboard"],
    ["zoria-shot-clip",   "ZORIA: Screenshot region → clipboard", "Print",        "shot-clip"],
    ["zoria-shot-region", "ZORIA: Screenshot region → file",      "Meta+Shift+R", "shot-region"],
    ["zoria-shot-full",   "ZORIA: Screenshot full screen",        "Meta+Shift+F", "shot-full"],
    ["zoria-night",       "ZORIA: Night light",                   "Meta+Shift+N", "night"]
];

binds.forEach(function (b) {
    registerShortcut(b[0], b[1], b[2], function () { send(b[3]); });
});

// Legacy cleanup for old parked terminal windows. New Admin terminals are native QML
// PTYs, but taming an already-running pre-upgrade window is harmless.
function tameAdminTerm(w) {
    if (!w || String(w.resourceClass).indexOf("zoria-admin-") !== 0) return;
    w.skipSwitcher = true;
    w.skipTaskbar = true;
    w.skipPager = true;
    w.noBorder = true;
    w.keepAbove = true;
    w.onAllDesktops = true;
}
workspace.windowAdded.connect(tameAdminTerm);
workspace.windowList().forEach(tameAdminTerm);

// Password dialogs (polkit, ksshaskpass, pinentry, kwallet) are normal windows and would open
// underneath the shell's overlay panels. Tell the shell so the launcher/admin panel step aside.
var authRe = /polkit|askpass|pinentry|kwalletd/i;
var authCount = 0;
function isAuth(w) {
    return !!w && authRe.test(String(w.resourceClass) + " " + String(w.resourceName));
}
workspace.windowAdded.connect(function (w) {
    if (!isAuth(w)) return;
    authCount++;
    send("auth-open");
});
workspace.windowRemoved.connect(function (w) {
    if (!isAuth(w)) return;
    authCount = Math.max(0, authCount - 1);
    if (authCount === 0) send("auth-close");
});

// Window list changes for the dock: one event per change instead of the shell polling
// KWin every 2 s with kdotool (each kdotool call injects a temporary script into KWin).
function windowsChanged() { send("windows"); }
function watchWindow(w) {
    if (!w) return;
    try { w.desktopsChanged.connect(windowsChanged); } catch (e) {}
}
workspace.windowAdded.connect(function (w) { watchWindow(w); windowsChanged(); });
workspace.windowRemoved.connect(windowsChanged);
workspace.windowActivated.connect(windowsChanged);
workspace.currentDesktopChanged.connect(windowsChanged);
workspace.windowList().forEach(watchWindow);

// Floating panels of the shell (modules/panels) are normal windows whose title is the panel
// name followed by a zero-width space (U+200B) — that invisible suffix is the marker:
// borderless (they draw their own frame), moved and resized natively by KWin, and kept out
// of Alt+Tab, taskbars and pagers (open them from the bar's PANELS menu or the launcher).
function tamePanel(w) {
    if (!isPanel(w)) return;
    w.noBorder = true;
    w.skipSwitcher = true;
    w.skipTaskbar = true;
    w.skipPager = true;
}
workspace.windowAdded.connect(function (w) {
    tamePanel(w);
    try { w.captionChanged.connect(function () { tamePanel(w); }); } catch (e) {}
});
workspace.windowList().forEach(tamePanel);

function isPanel(w) {
    var c = w ? String(w.caption) : "";
    return c.length > 0 && c.charAt(c.length - 1) === "\u200b";
}

// The shell's own apps, DRAGNET (the browser) behaves like the panels.
function tameBrowser(w) {
    if (!w || ["dragnet"].indexOf(String(w.resourceClass)) < 0) return;
    w.skipSwitcher = true;
    w.skipTaskbar = true;
    w.skipPager = true;
}
workspace.windowAdded.connect(tameBrowser);
workspace.windowList().forEach(tameBrowser);
