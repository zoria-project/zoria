// Shortcuts.qml — your own global key bindings (TUNER → SHORTCUTS).
//
// KWin owns global shortcuts on Plasma 6 Wayland, and a KWin script cannot start programs,
// so the shell writes a small generated KWin script (~/.local/share/kwin/scripts/zoria-user)
// that registers every binding and answers it with the same harmless D-Bus ping the fixed
// shortcuts use (NameHasOwner "re.v1.u-<slug>", picked up by services/Hotkeys.qml).
//
// Because the shortcut NAME contains the key, changing the key registers a new shortcut and
// KWin takes the new key as its default. They all show up in
// System Settings → Shortcuts → KWin, so they can also be rebound there.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string home: Quickshell.env("HOME") || "~"
    readonly property string pkg: home + "/.local/share/kwin/scripts/zoria-user"
    readonly property string reloader: Quickshell.shellPath("scripts/kwin-user.sh")

    // [{ key: "Meta+Shift+Z", action: "panel:media" }]
    property var binds: []
    property bool loaded: false          // the file has been read (or found missing)
    property bool dirty: false           // something is waiting to be written
    property string status: ""

    function q(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'" }
    function slug(key) {
        return String(key).toLowerCase().replace(/\+/g, "-").replace(/[^a-z0-9-]/g, "")
    }

    // ------------------------------------------------------------------ what a binding can do
    readonly property var actions: {
        const out = [
            { id: "ui:launcher", label: "launcher" },
            { id: "ui:workspaces", label: "workspace switcher" },
            { id: "ui:tasklist", label: "Task List" },
            { id: "ui:screensaver", label: "screensaver now" },
            { id: "switch:next", label: "window switcher: next" },
            { id: "switch:prev", label: "window switcher: previous" },
            { id: "ui:control", label: "CONTROL — control center" },
            { id: "ui:admin", label: "admin panel" },
            { id: "ui:clipboard", label: "clipboard history" },
            { id: "voice", label: "speak: held, your words come where you write" },
            { id: "ui:media", label: "media popup" },
            { id: "ui:overview", label: "window overview" },
            { id: "ui:grid", label: "desktops as a grid" },
            { id: "ui:desktop", label: "show the desktop, and the windows again" },
            { id: "ui:night", label: "night light" },
            { id: "ui:cinema", label: "SEANS — cinema mode" },
            { id: "ui:game", label: "GAME — game mode" },
            { id: "ui:cart", label: "CART — the couch screen" },
            { id: "ui:dnd", label: "do not disturb" },
            { id: "ui:awake", label: "no sleep" },
            { id: "ui:reload", label: "reload the shell" },
            { id: "ui:help", label: "shortcut sheet" },
            { id: "ui:session", label: "session: lock, sleep, log out, restart, shut down" },
            { id: "ui:menu", label: "the menu for everything" },
            { id: "ui:console", label: "drop-down console" },
            { id: "ui:scanner", label: "window scanner: each window's load, on the window" },
            { id: "ui:winmenu", label: "window menu of the focused window" },
            { id: "ui:winmenu-pointer", label: "window menu of the window under the pointer" },
            { id: "ui:winmenu-release", label: "end of a held gesture on the window menu" },
            { id: "theme:next", label: "next colour pack" },
            { id: "theme:prev", label: "previous colour pack" },
            { id: "theme:wallpaper", label: "palette from the wallpaper" },
            { id: "wall:random", label: "random wallpaper" },
            { id: "shot:region-clip", label: "screenshot → clipboard" },
            { id: "shot:region", label: "screenshot region → file" },
            { id: "shot:full", label: "screenshot full screen" },
            { id: "shot:ocr", label: "text from a screen region → clipboard" },
            { id: "bug:report", label: "bug report: screen, logs, versions → ~/zoria-bugs" },
            { id: "media:toggle", label: "play / pause" },
            { id: "media:next", label: "next track" },
            { id: "media:previous", label: "previous track" },
            { id: "nox:selection", label: "NOX: send the selected text" },
            { id: "nox:clipboard", label: "NOX: send what is in the clipboard" },
            { id: "nox:window", label: "NOX: what is the focused window's program doing" },
            { id: "rec:region", label: "record a region / stop" },
            { id: "rec:screen", label: "record the screen / stop" },
            { id: "rec:gif", label: "last recording → GIF" }
        ]
        for (const p of Panels.list) out.push({ id: "panel:" + p.key, label: p.label + " — panel" })
        out.push({ id: "cmd:", label: "shell command…" })
        return out
    }
    function actionLabel(a) {
        if (String(a).startsWith("cmd:")) return "run: " + String(a).slice(4)
        const m = actions.find(x => x.id === a)
        return m ? m.label : a
    }

    // ------------------------------------------------------------------ editing
    function add(key, action) {
        if (!key || !action) return
        const list = binds.filter(b => b.key !== key)
        list.push({ key: key, action: action })
        binds = list
        commit()
    }
    function removeAt(i) {
        const list = binds.slice()
        list.splice(i, 1)
        binds = list
        commit()
    }
    function setAction(i, action) {
        const list = binds.slice()
        if (!list[i]) return
        list[i] = { key: list[i].key, action: action }
        binds = list
        commit()
    }
    function setKey(i, key) {
        const list = binds.slice()
        if (!list[i] || !key) return
        list[i] = { key: key, action: list[i].action }
        binds = list
        commit()
    }
    // A FileView whose file does not exist yet may never report anything, and gating the
    // write on that left a binding registered in KWin but absent from disk — after a reload
    // the shell no longer knew about a key it had taken. So the write is queued instead.
    function commit() {
        dirty = true
        flush()
        writeTimer.restart()
    }
    function flush() {
        if (!loaded || !dirty) return
        file.setText(JSON.stringify(binds, null, 2) + "\n")
        dirty = false
    }
    onLoadedChanged: flush()
    Timer {                       // nothing came back from the file: treat it as empty
        interval: 1500
        running: !root.loaded
        onTriggered: root.loaded = true
    }

    // ------------------------------------------------------------------ the generated KWin script
    function script() {
        const rows = binds.filter(b => b.key && b.action)
            .map(b => "[" + JSON.stringify(slug(b.key)) + "," + JSON.stringify(b.key) + ","
                    + JSON.stringify(actionLabel(b.action)) + "]")
        return "// generated by ZORIA (TUNER -> SHORTCUTS) — rewritten on every change\n"
            + "function send(a) {\n"
            + "    callDBus(\"org.freedesktop.DBus\", \"/org/freedesktop/DBus\", \"org.freedesktop.DBus\",\n"
            + "             \"NameHasOwner\", \"re.v1.\" + a);\n"
            + "}\n"
            + "var binds = [" + rows.join(",\n             ") + "];\n"
            + "binds.forEach(function (b) {\n"
            + "    registerShortcut(\"zoria-u-\" + b[0], \"ZORIA: \" + b[2], b[1], function () { send(\"u-\" + b[0]); });\n"
            + "});\n"
    }
    readonly property string metadata: JSON.stringify({
        KPlugin: {
            Id: "zoria-user",
            Name: "ZORIA user shortcuts",
            Description: "Key bindings you made in TUNER",
            Version: "1.0",
            License: "MIT",
            EnabledByDefault: true
        },
        "X-Plasma-API": "javascript",
        "X-Plasma-MainScript": "code/main.js",
        KPackageStructure: "KWin/Script"
    }, null, 2)

    property bool again: false          // bound anew while the last ones were being written
    function install() {
        if (writer.running) { again = true; return }
        if (Compositor.nativeSession) {
            writer.command = (Compositor.hyprland || Compositor.wayfire)
                ? [Quickshell.shellPath("bin/zoria-helper"), "apply", "shortcuts", JSON.stringify(binds)]
                : [Quickshell.shellPath("bin/zoria-helper"), "labwc", "shortcuts", JSON.stringify(binds)]
            writer.running = true
            return
        }
        const code = pkg + "/contents/code"
        // with nothing bound there is nothing to register — and an empty script keeps KWin
        // from holding on to keys of bindings that no longer exist
        if (binds.length === 0 && !installed) return
        writer.command = ["sh", "-c",
            "mkdir -p " + q(code)
            + " && printf '%s' " + q(metadata) + " > " + q(pkg + "/metadata.json")
            + " && printf '%s' " + q(script()) + " > " + q(code + "/main.js")
            + " && sh " + q(reloader)]
        writer.running = true
    }
    property bool installed: false
    Timer { id: writeTimer; interval: 500; onTriggered: { root.installed = true; root.install() } }
    Process {
        id: writer
        onExited: if (root.again) { root.again = false; Qt.callLater(root.install) }
        stdout: StdioCollector { onStreamFinished: root.status = text.trim() }
        stderr: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim() }
    }

    // ------------------------------------------------------------------ a shortcut fired
    function fire(slugged) {
        const b = binds.find(x => slug(x.key) === slugged)
        if (b) run(b.action)
    }
    function run(action) {
        const a = String(action)
        const arg = a.slice(a.indexOf(":") + 1)
        if (a.startsWith("fkey:")) { FKeys.press(parseInt(arg, 10)); return }            // Super+F1..F10: the apps of the DOS key bar
        if (a.startsWith("panel:")) { Panels.toggle(arg); return }
        if (a === "voice-on") { Voice.down(); return }                        // a key held (assets/keys.json, "hold")
        if (a === "voice-off") { Voice.up(); return }
        if (a === "voice") { Voice.down(); Voice.up(); return }               // KDE, where a key has no way up: press, speak, press
        if (a === "ui:session" && Voice.on) { Voice.drop(); return }          // Esc with Super still held
        if (a.startsWith("switch:")) { Ui.switchStep(arg === "prev" ? -1 : 1); return }          // the Alt+Tab list
        if (a.startsWith("cmd:")) { Quickshell.execDetached(["sh", "-c", arg]); return }
        if (a === "shot:ocr") { Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/ocr.sh")]); return }
        if (a === "bug:report") { Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/bug-report.sh")]); return }
        if (a.startsWith("shot:")) {
            Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/screenshot.sh"), arg, Config.screenshotDir, "0"])
            return
        }
        if (a.startsWith("media:")) {
            if (arg === "next") Media.next()
            else if (arg === "previous") Media.previous()
            else Media.toggle()
            return
        }
        if (a === "nox:window") { Nox.aboutWindow(); return }
        if (a.startsWith("nox:")) { Nox.attachPaste(arg === "selection" ? "selection" : "clipboard"); return }    // services/Nox.qml
        if (a.startsWith("theme:")) {
            if (arg === "prev") Themes.next(-1)
            else if (arg === "wallpaper") Themes.fromWallpaper()
            else Themes.next(1)
            return
        }
        if (a.startsWith("wall:")) { Wallpaper.command(arg === "theme" ? "theme" : "random"); return }
        if (a.startsWith("rec:")) {
            if (arg === "gif") Rec.gifCommand("")
            else Rec.toggle(arg)
            return
        }
        switch (arg) {
        case "launcher": Ui.toggleLauncher(); break
        case "control": Ui.toggleSidebar(); break
        case "admin": Ui.toggleAdmin(); break
        case "workspaces": Ui.toggleWorkspaces(); break
        case "tasklist": Ui.toggleTaskList(); break
        case "clipboard": if (Ui.launcher) Ui.launcher = false; else Ui.openClipboard(); break
        case "media": Ui.toggleMedia(); break
        case "overview": KWin.overview(); break
        case "grid": KWin.grid(); break
        case "desktop": KWin.showDesktop(); break
        case "night": Display.toggleNight(); break
        case "cinema": Cinema.toggle(); break
        case "game": Game.toggle(); break
        case "cart": Cart.toggle(); break
        case "dnd": Notifs.dnd = !Notifs.dnd; break
        case "awake": SleepLock.toggle(); break
        case "reload": ShellLock.reload(true); break
        case "help": Ui.toggleHelp(); break
        case "session": Ui.toggleSession(); break
        case "menu": Ui.toggleMenu(); break
        case "console": Ui.toggleConsole(); break
        case "scanner": Ui.toggleScanner(); break
        case "winmenu": if (Scan.menuFor !== "") Scan.closeMenu(); else Scan.menuForFocused(); break
        // the middle button: over the shell's own bar, dock or desktop what it does there; with a menu out, a click
        // on it (the compositor took the button); else the menu of the window under the pointer
        case "winmenu-pointer": if (Ui.middleAction) Ui.middleAction(); else if (Scan.menuFor !== "") Scan.pick(); else Scan.menuAtPointer(true); break
        case "winmenu-release": Scan.pointerReleased(); break
        case "screensaver": Ui.screensaver = !Ui.screensaver; break
        case "popup-audio": Ui.targetScreen = Quickshell.screens[0]; Ui.togglePopup("audio", Ui.targetScreen); break
        case "popup-calendar": Ui.targetScreen = Quickshell.screens[0]; Ui.togglePopup("calendar", Ui.targetScreen); break
        case "popup-net": Ui.targetScreen = Quickshell.screens[0]; Ui.togglePopup("net", Ui.targetScreen); break
        case "places": Ui.targetScreen = Quickshell.screens[0]; Ui.togglePopup("places", Ui.targetScreen); break
        }
    }

    FileView {
        id: file
        path: Quickshell.statePath("shortcuts.json")
        printErrors: false
        onLoaded: {
            try {
                const v = JSON.parse(file.text())
                if (Array.isArray(v)) root.binds = v
            } catch (e) {}
            root.loaded = true
            if (root.binds.length > 0) root.install()
        }
        onLoadFailed: root.loaded = true
    }
}
