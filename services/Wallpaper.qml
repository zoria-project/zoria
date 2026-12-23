// Wallpaper.qml — which wallpaper Plasma shows, and the ones you can pick from.
// Plasma keeps owning the desktop; this only asks it to switch, and optionally rebuilds
// the shell's palette from the new picture.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string home: Quickshell.env("HOME") || "~"
    readonly property string tool: Quickshell.shellPath("scripts/wallpaper.sh")
    readonly property string dir: Config.wallpaperDir.startsWith("/") ? Config.wallpaperDir
        : home + "/" + Config.wallpaperDir

    property var files: []
    property string current: ""                       // your own wallpaper ("" = none chosen)
    // what the desktop shows: the preset's picture while wallpaperFromPreset is on (or nothing of your own is set), else yours
    // A living one is a folder of SCRIM's (a shader, its drawings and still.png). What stands for it everywhere a picture is
    // wanted (the lock, the palette, the login screen, a desktop without SCRIM) is that still; services/Scenes.qml has it move.
    readonly property string presetScene: Config.presetScene !== "" ? Quickshell.shellPath("vendor/scrim/scenes/" + Config.presetScene) : ""
    property string chosenScene: ""                   // the folder of your own choice, when it is one
    readonly property string scene: presetPicture !== "" && shown === presetPicture ? presetScene
        : chosenScene !== "" && current === chosenScene + "/still.png" ? chosenScene : ""
    readonly property string presetPicture: presetScene !== "" ? presetScene + "/still.png" : Config.presetWallpaper !== "" ? Quickshell.shellPath("assets/wallpapers/" + Config.presetWallpaper) : ""
    readonly property string shown: presetPicture !== "" && (Config.wallpaperFromPreset || current === "") ? presetPicture : current
    function usePresetPicture(on) { Settings.set(Settings.schema.find(i => i.target === "config" && i.key === "wallpaperFromPreset"), on) }
    property string status: ""

    function refresh() {
        if (!listProc.running) { listProc.command = ["sh", tool, "list", dir]; listProc.running = true }
        if (!curProc.running) curProc.running = true
    }
    onDirChanged: refresh()

    property var waiting: null          // asked while the one before was still being set: the last one wins
    function start(command) {
        if (setProc.running) { waiting = command; return }
        setProc.handled = false
        setProc.command = command
        setProc.running = true
    }
    function setScene(folder) { set(folder + "/still.png"); chosenScene = String(folder) }
    function set(path) {
        chosenScene = ""
        current = String(path)          // optimistic: the script echoes it back anyway
        if (Config.wallpaperFromPreset) usePresetPicture(false)        // your own choice wins over the preset's picture
        start(["sh", tool, "set", String(path)])
        status = "setting…"
    }
    function random() {
        chosenScene = ""
        if (Config.wallpaperFromPreset) usePresetPicture(false)
        start(["sh", tool, "random", dir])
        status = "picking…"
    }
    // one place for "the wallpaper really changed", whichever of the two signals gets here first
    function settled() {
        if (setProc.handled) return
        setProc.handled = true
        status = current.split("/").pop()
        remember()
        if (Config.wallpaperTheme) Themes.fromWallpaper(current)
    }
    function command(line) {
        const a = String(line || "").trim()
        if (a === "" || a.toLowerCase() === "random") { random(); return }
        if (a.toLowerCase() === "theme") { Themes.fromWallpaper(); return }
        set(a.startsWith("~/") ? home + a.slice(1) : a)
    }

    Process {
        id: listProc
        stdout: StdioCollector {
            onStreamFinished: root.files = text.split("\n").filter(l => l.trim() !== "")
        }
    }
    Process {
        id: curProc
        command: ["sh", Quickshell.shellPath("scripts/wallpaper.sh"), "current"]
        stdout: StdioCollector { onStreamFinished: root.current = text.trim() }
    }
    Process {
        id: setProc
        property bool handled: false
        // do NOT re-read Plasma after a change: it flushes its config lazily and would hand
        // back the previous wallpaper — what we just set is the truth
        stdout: StdioCollector {
            onStreamFinished: {
                const t = text.trim()
                if (t === "" || root.waiting) return
                root.current = t
                root.settled()
            }
        }
        stderr: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim() }
        onExited: code => {
            if (root.waiting) { const w = root.waiting; root.waiting = null; Qt.callLater(() => root.start(w)); return }
            if (code === 0) root.settled()
        }
    }

    // remembered across restarts, because Plasma's own config can be minutes behind
    function remember() {
        if (stateFile.loadedOnce) stateFile.setText(JSON.stringify({ current: root.current, scene: root.chosenScene }) + "\n")
        else rememberLater.restart()
    }
    Timer { id: rememberLater; interval: 1500; onTriggered: { stateFile.loadedOnce = true; root.remember() } }
    FileView {
        id: stateFile
        property bool loadedOnce: false
        path: Quickshell.statePath("wallpaper.json")
        printErrors: false
        onLoaded: {
            try {
                const all = JSON.parse(stateFile.text()) || {}, v = all.current || ""
                if (all.scene && root.chosenScene === "") root.chosenScene = String(all.scene)
                if (v !== "" && root.current === "") root.current = v
            } catch (e) {}
            loadedOnce = true
        }
        onLoadFailed: loadedOnce = true
    }

    Component.onCompleted: refresh()
}
