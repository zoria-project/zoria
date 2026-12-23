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
        loader.command = [Quickshell.shellPath("bin/zoria-helper"), "icons", "map", Config.shellIconTheme || ""]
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
        let path = s.slice(7).split("?")[0]
        try { path = decodeURIComponent(path) } catch (e) {}
        return monoDirs.some(d => path.indexOf(d) === 0)
    }

    // ZORIA's own programs have their pictures in the shell's folder too: in a checkout, or before the package that brings a new
    // one, no icon theme knows them, and the window would wear the shell's own mark instead (the hare)
    readonly property var shipped: ["lacquer", "locket", "zoria-dragnet", "zoria-files", "zoria-nox", "zoria-raven", "zoria-scrim", "zoria-siphon", "zoria-strata", "zoria-sysadmin", "zoria-weles"]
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
        // before Qt is asked: it cuts a name it does not know at its dash, and zoria-strata became zoria
        for (const k of cands) if (shipped.indexOf(k) >= 0) return "file://" + Quickshell.shellPath("assets/app-icons/" + k + ".svg")
        for (const k of cands) {
            try {
                const p = Quickshell.iconPath(String(k), true) || ""
                if (p !== "") return p
            } catch (e) {}
        }
        return ""
    }

    // ---- your own picture for an application (ROADMAP 70; Config.iconOverrides, desktop id -> path). Every place asks
    // resolve() with the entry's icon name or the window's class, so the picture is found by either.
    readonly property var ownByIcon: {
        const out = {}, own = Config.iconOverrides || {}
        for (const id in own) {
            const e = DesktopEntries.byId(id) || DesktopEntries.byId(String(id).replace(/\.desktop$/, ""))
            if (e && e.icon) out[String(e.icon)] = own[id]
            out["id:" + String(id).replace(/\.desktop$/, "").toLowerCase()] = own[id]
        }
        return out
    }
    function own(iconName, cls) {
        const m = ownByIcon
        const p = (iconName && m[String(iconName)]) || (cls && m["id:" + String(cls).toLowerCase()]) || ""
        return p ? "file://" + p : ""
    }
    function hasOwn(id) { return !!(Config.iconOverrides || {})[id] }
    function setOwn(id, path) {
        const m = Object.assign({}, Config.iconOverrides || {})
        if (path) m[id] = path; else delete m[id]
        Settings.set(Settings.schema.find(i => i.key === "iconOverrides"), m)
    }
    // the file dialog, then that picture for that application
    property string pickingFor: ""
    function pickOwn(id) { if (ownPicker.running) return; pickingFor = id; ownPicker.running = true }      // one dialog at a time
    property Process ownPicker: Process {
        command: ["sh", Quickshell.shellPath("scripts/avatar.sh"), "pick", "A picture for this application"]
        stdout: StdioCollector { onStreamFinished: { const f = text.trim(); if (f !== "" && root.pickingFor !== "") root.setOwn(root.pickingFor, f); root.pickingFor = "" } }
    }
    // ---- applications on the desktop as shortcuts (Config.desktopShortcuts)
    function onDesk(id) { return (Config.desktopShortcuts || []).indexOf(id) >= 0 }
    function setOnDesk(id, on) {
        const list = (Config.desktopShortcuts || []).filter(k => k !== id)
        if (on) list.push(id)
        Settings.set(Settings.schema.find(i => i.key === "desktopShortcuts"), list)
    }
    function desktopPathAction(path) {
        const remove = Config.desktopFiles.indexOf(path) >= 0
        return { label: remove ? "Remove Desktop Shortcut" : "Add Desktop Shortcut", run: () => {
            if (!path.startsWith("/")) return
            const next = Config.desktopFiles.filter(p => p !== path)
            if (!remove) next.push(path)
            Settings.setConfig("desktopFiles", next)
        } }
    }
    // what a right click on an application offers, everywhere (launchers, the desktop): the same list
    function appMenu(entry, after) {
        if (!entry) return []
        const id = String(entry.id), done = after || (() => {})
        const list = [{ label: "Open", run: () => { done(); AppStart.run(entry) } },
                      { label: Pins.has(id) ? "Unpin" : "Pin", run: () => Pins.toggle(id) },
                      { label: onDesk(id) ? "Remove Desktop Shortcut" : "Add Desktop Shortcut", run: () => setOnDesk(id, !onDesk(id)) },
                      null,
                      { label: "Change Icon…", run: () => { done(); pickOwn(id) } }]
        if (hasOwn(id)) list.push({ label: "Restore Default Icon", run: () => setOwn(id, "") })
        return list
    }

    function resolve(iconName, cls) {
        let p = own(iconName, cls)
        if (p !== "") return p
        const c = String(cls || "").trim()
        // the entry guessed for a program of ours that has none installed yet is another one's (Settings, for STRATA)
        if (shipped.indexOf(c) >= 0) return lookupSingle(c)
        p = lookupSingle(iconName)
        if (p !== "") return p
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
        const fm = Config.fileManager || "zoria-files"
        if (selectFile)
            Quickshell.execDetached(["sh", script, "--fm", fm, "--select", String(target)])
        else
            Quickshell.execDetached(["sh", script, "--fm", fm, String(target || Quickshell.env("HOME") || "/")])
    }
}
