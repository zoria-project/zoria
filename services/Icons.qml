// Icons.qml — shared application icon resolution across launcher, dock, taskbar and desktop (ROADMAP 41):
// resolves desktop entries' Icon= values as absolute file paths or theme names across the active theme and its
// recursive Inherits= chain, returning "" when missing so AppIcon draws a legible initials tile.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    property var themeMap: ({})
    property int generation: 0
    property bool pendingReload: false

    function reload() {
        if (loader.running) {
            pendingReload = true
            return
        }
        pendingReload = false
        loader.command = [Quickshell.shellPath("bin/revish-helper"), "icons", "map", Config.shellIconTheme || ""]
        loader.running = true
    }

    Connections {
        target: Config
        function onIconRevisionChanged() { root.reload() }
        function onShellIconThemeChanged() { root.reload() }
    }
    Component.onCompleted: reload()

    Process {
        id: loader
        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    const parsed = JSON.parse(text.trim() || "{}")
                    if (parsed && typeof parsed === "object") root.themeMap = parsed
                } catch (e) {
                    root.themeMap = ({})
                }
                root.generation++
                if (root.pendingReload) root.reload()
            }
        }
    }

    // Under a monochrome icon theme only that theme's own icons are drawn in the surface's ink; an icon that comes
    // from anywhere else (hicolor, pixmaps, a path of its own) keeps its original look (the user, 2026-12-09).
    readonly property var monoDirs: String((themeMap || {})[" mono"] || "").split("\n").filter(d => d !== "")
    function monoThemed(source) {
        const s = String(source || "")
        if (s.indexOf("file://") !== 0) return true                 // Qt's own lookup: the desktop's theme
        const path = decodeURIComponent(s.slice(7).split("?")[0])
        return monoDirs.some(d => path.indexOf(d) === 0)
    }

    function lookupSingle(name) {
        const unusedRev = Config.iconRevision
        const unusedGen = root.generation
        void unusedRev; void unusedGen
        if (!name) return ""
        let s = String(name).trim()
        if (s === "") return ""
        if (s.indexOf("file://") === 0) s = s.slice(7)
        if (s.indexOf("/") === 0) return "file://" + s
        const map = root.themeMap || {}
        const cands = [s]
        const stripped = s.replace(/\.(png|svg|xpm)$/i, "")
        if (stripped !== s) cands.push(stripped)
        const low = stripped.toLowerCase()
        if (cands.indexOf(low) < 0) cands.push(low)
        for (const k of cands) {
            if (map[k]) return "file://" + map[k]
        }
        for (const k of cands) {
            try {
                const p = Quickshell.iconPath(String(k), true) || ""
                if (p !== "") return p
            } catch (e) {}
        }
        return ""
    }

    function resolve(iconName, cls) {
        let p = lookupSingle(iconName)
        if (p !== "") return p
        const c = String(cls || "").trim()
        if (c === "") return ""
        const tail = c.indexOf(".") >= 0 ? c.split(".").pop() : c
        const head = c.split("-")[0]
        for (const cand of [c, c.toLowerCase(), tail, tail.toLowerCase(), head.toLowerCase()]) {
            p = lookupSingle(cand)
            if (p !== "") return p
        }
        return ""
    }

    // Open a folder, trash:/// or --select FILE in the configured file manager inside the session's private profile (ROADMAP 40, 50)
    function openFolder(target, selectFile) {
        const script = Quickshell.shellPath("scripts/open-folder.sh")
        const fm = Config.fileManager || "nemo"
        if (selectFile)
            Quickshell.execDetached(["sh", script, "--fm", fm, "--select", String(target)])
        else
            Quickshell.execDetached(["sh", script, "--fm", fm, String(target || Quickshell.env("HOME") || "/")])
    }
}
