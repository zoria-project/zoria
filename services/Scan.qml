// Scan.qml — what the window scanner sees and what the window menu does (modules/scan, bin/zoria-helper scan).
// Nothing runs until the scanner (Super+I) or a window menu (Super+Alt+I, or a right click in the scanner) is open:
// then the helper (tools/helper/scan.cpp) reads once a second where each window is and what its program costs (processor, private
// memory, connections, time running; its whole process tree), and stops the moment both are closed.
// Hyprland and Wayfire say where every window is and which process owns it; labwc and KWin do not, so there the scanner
// is a list of the windows the shell knows, with the load of the program each one's id names (a guess by name: kill is
// never offered on a guess).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import qs.config

Singleton {
    id: root

    readonly property string backend: Compositor.hyprland ? "hyprland" : Compositor.wayfire ? "wayfire" : "names"
    readonly property bool placed: backend !== "names"          // the windows have places to draw on
    property bool pendingFocused: false                         // a window menu for the focused window, once data comes
    property bool pendingPointer: false                         // ... for the window under the pointer (the middle button)
    property bool pendingHeld: false                            // ... with the button still down
    property bool menuHeld: false                               // the menu came out under a held middle button
    signal released()                                           // the held button went up: the wheel takes its field
    signal picked()                                             // a middle click while the menu is out: as a click on it
    readonly property bool wanted: Ui.scanner || menuFor !== "" || pendingFocused || pendingPointer
    readonly property bool reading: wanted || ShotPick.active     // the screenshot picker marks windows too (modules/shot)

    property var raw: []                // the windows as the helper reports them
    property var apps: ({})             // names mode: app id -> load
    property var can: ({})              // what this compositor lets the menu do
    property string focusedOutput: ""
    property var cursor: null           // { output, x, y } where the pointer is (Hyprland)
    property bool ready: false

    property string target: ""          // the window the scanner points at (a click, Tab)
    property int wantPid: 0             // SONAR's "scan process": point at this program's window once the scanner reads
    property string menuFor: ""         // the window whose menu is open
    property string menuOutput: ""
    property real menuX: 0
    property real menuY: 0

    // names mode: the windows the shell knows (the window-list protocol, or kdotool on KWin)
    readonly property var appIds: placed ? [] : Windows.windows.map(w => w.cls).filter((c, i, a) => c && a.indexOf(c) === i)
    readonly property var windows: placed ? raw : Windows.windows.map((w, i) => {
        const a = apps[w.cls] || {}
        return {
            id: "n" + i, ref: w.id, app: w.cls, pid: a.pid || 0, output: "",
            title: Compositor.nativeSession ? String(w.id.title || "") : String(Windows.titles[w.id] || ""),
            focused: Compositor.nativeSession ? w.id === ToplevelManager.activeToplevel : w.id === Windows.activeId,
            cpu: a.cpu === undefined ? null : a.cpu, mem: a.mem || 0, conns: a.conns || 0, up: a.up || 0, procs: a.procs || 0,
            floating: false, pinned: false, above: null, ws: 0, guessed: true, instances: a.instances || 0
        }
    })
    readonly property var targetWin: find(target)
    readonly property var menuWin: find(menuFor)
    // The one that costs most, when it costs anything worth pointing at (a quarter of a core); one program's windows
    // share a process, so the first of them speaks for it.
    readonly property var heaviest: {
        let best = null
        for (const w of windows) if (w.cpu !== null && w.cpu >= 25 && (!best || w.cpu > best.cpu)) best = w
        return best
    }
    function heavy(w) { return !!w && !!heaviest && w.pid > 0 && w.pid === heaviest.pid }
    function find(id) { return id === "" ? null : windows.find(w => String(w.id) === String(id)) || null }
    function on(output) { return windows.filter(w => w.output === output) }

    // ------------------------------------------------------------------------------------------------ the menu
    function openMenu(id, output, x, y) {
        menuFor = String(id); menuOutput = output; menuX = x; menuY = y
        target = String(id)
    }
    function closeMenu() { menuFor = ""; pendingFocused = false; pendingPointer = false; pendingHeld = false; menuHeld = false }
    // The middle button: the menu of the window under the pointer, at the pointer. Hyprland and Wayfire say where it is
    // (over no window, nothing happens); labwc does not, but has focused the window under it first: that one's menu.
    function menuAtPointer(held) {
        // where the pointer is now, not at the last reading (up to a second old): ask for a reading at once
        pendingPointer = true
        pendingHeld = !!held
        if (watch.running) watch.write("now\n")
    }
    // two windows under the pointer: the one that lies on top (front: 0 is over all), never the smaller one behind it
    function openAtPointer(held) {
        const c = cursor
        let w = null
        if (placed && c)
            for (const x of windows)
                if (x.output === c.output && c.x >= x.x && c.x < x.x + x.w && c.y >= x.y && c.y < x.y + x.h && (!w || (x.front !== undefined && w.front !== undefined ? x.front < w.front : x.w * x.h < w.w * w.h))) w = x
        if (w) { openMenu(w.id, w.output, c.x, c.y); menuHeld = !!held || pendingHeld }
        else if (!(placed && c)) { menuForFocused(); menuHeld = false }
        pendingPointer = false
        pendingHeld = false
    }
    function pointerReleased() {
        if (pendingPointer) { pendingHeld = false; return }         // let go before the menu was out: it waits for a click
        if (menuFor !== "" && menuHeld) { menuHeld = false; released() }
    }
    function pick() { if (menuFor !== "") picked() }
    // Super+Alt+I: the menu of the focused window, under the pointer when it is known, else in the window's middle
    // (the menu opens before the wait ends: ending the wait first would stop the reading under it)
    function menuForFocused() {
        if (!ready) { pendingFocused = true; return }
        const w = windows.find(x => x.focused) || null
        if (w && !placed) openMenu(w.id, "", -1, -1)
        else if (w) {
            const c = cursor && cursor.output === w.output && cursor.x >= w.x && cursor.x < w.x + w.w && cursor.y >= w.y && cursor.y < w.y + w.h ? cursor : null
            openMenu(w.id, w.output, c ? c.x : w.x + w.w / 2, c ? c.y : w.y + w.h / 2)
        }
        pendingFocused = false
    }

    // The six things a window menu does, in the wheel's order (clockwise from the top: Close and Kill sit opposite
    // each other, never side by side) and the column's (Kill last, apart). Each says whether it can be done here and
    // whether it is on now.
    function actionsFor(w) {
        const c = can, here = !!w
        const floatKey = c.float ? "float" : "maximize"
        return [
            { key: "close", label: "Close", glyph: Theme.gClose, letter: "C", enabled: here && !!c.close, on: false, sure: false },
            { key: "pin", label: "Pin", long: "On every workspace", glyph: Theme.gPin, letter: "P", enabled: here && !!c.pin, on: here && !!w.pinned, sure: false },
            { key: "top", label: "On top", long: "Always on top", glyph: Theme.gOnTop, letter: "T", enabled: here && !!c.top, on: here && !!w.above, sure: false },
            { key: "kill", label: "Kill", long: "Kill the program", glyph: Theme.gKill, letter: "K", enabled: here && !!c.kill && w.pid > 0 && !w.guessed, on: false, sure: true },
            { key: "move", label: "Move", long: "Move to workspace", glyph: Theme.gMoveTo, letter: "M", enabled: here && !!c.move, on: false, sure: false, more: true },
            { key: floatKey, label: c.float ? (here && w.floating ? "Tile" : "Float") : "Maximize", long: c.float ? (here && w.floating ? "Tile" : "Float") : "Maximize",
              glyph: Theme.gFloat, letter: "F", enabled: here && (!!c.float || !!c.maximize), on: false, sure: false }
        ]
    }
    readonly property var columnOrder: [0, 5, 1, 2, 4, 3]       // Close, Float, Pin, On top, Move, Kill

    function run(key, w, arg) {
        if (!w) return
        const helper = Quickshell.shellPath("bin/zoria-helper")
        if (key === "kill") {
            if (w.pid > 0 && !w.guessed && can.kill) Quickshell.execDetached([helper, "scan", "kill", String(w.pid)])
        } else if (key === "maximize") {
            const t = toplevelOf(w)
            if (t) t.maximized = !t.maximized
        } else if (!placed) {
            if (key === "close") Windows.closeWindow(w.ref)
        } else {
            let a = arg
            if (key === "pin" && backend === "wayfire") a = w.pinned ? "off" : "on"
            if (key === "top") a = w.above ? "off" : "on"
            Quickshell.execDetached([helper, "scan", "act", backend, key, String(w.id)].concat(a === undefined ? [] : [String(a)]))
        }
    }
    function focus(w) {
        if (!w) return
        if (placed) Quickshell.execDetached([Quickshell.shellPath("bin/zoria-helper"), "scan", "act", backend, "focus", String(w.id)])
        else Windows.activate(w.ref)
    }
    function toplevelOf(w) {
        if (!w) return null
        if (!placed) return Compositor.nativeSession ? w.ref : null
        return ToplevelManager.toplevels.values.find(t => t.appId === w.app && t.title === w.title) || null
    }

    // ------------------------------------------------------------------------------------------------ figures
    function entry(app) { return app ? (DesktopEntries.byId(app) || DesktopEntries.heuristicLookup(app)) : null }
    function appName(app) {
        const e = entry(app)
        if (e && e.name) return e.name
        const t = String(app || "?").split(".").pop()
        return t.charAt(0).toUpperCase() + t.slice(1)
    }
    function iconOf(app) {
        const e = entry(app)
        try { return Quickshell.iconPath(String(e && e.icon ? e.icon : app), true) || Quickshell.iconPath("application-x-executable", true) } catch (x) { return "" }
    }
    function percent(v) { return v === null || v === undefined ? "—" : (v >= 10 ? Math.round(v) : v < 0.05 ? 0 : v.toFixed(1)) + "%" }
    function size(b) {
        if (!b) return "0"
        const u = ["B", "K", "M", "G", "T"]
        let i = 0
        while (b >= 1024 && i < u.length - 1) { b /= 1024; i++ }
        return (i >= 3 && b < 10 ? b.toFixed(1) : Math.round(b)) + u[i]
    }
    function age(s) {
        if (!s) return "—"
        const d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), m = Math.floor(s % 3600 / 60)
        return d > 0 ? d + "d" + h + "h" : h > 0 ? h + "h" + (m < 10 ? "0" : "") + m + "m" : m > 0 ? m + "m" : Math.floor(s) + "s"
    }
    function plainAge(s) {
        if (!s) return "—"
        const d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), m = Math.floor(s % 3600 / 60)
        return d > 0 ? d + " d " + h + " h" : h > 0 ? h + " h " + m + " min" : m > 0 ? m + " min" : Math.floor(s) + " s"
    }

    // ------------------------------------------------------------------------------------------------ the reading
    function parse(line) {
        let d
        try { d = JSON.parse(line) } catch (e) { return }
        root.raw = (d.windows || []).map(w => Object.assign({}, w, { id: String(w.id) }))
        root.apps = d.apps || {}
        root.can = d.can || {}
        root.focusedOutput = d.focusedOutput || ""
        root.cursor = d.cursor || null
        root.ready = true
        if (root.menuFor !== "" && !root.menuWin) root.closeMenu()                // its window is gone
        if (root.target !== "" && !root.targetWin) root.target = ""
        if (root.wantPid > 0) { const w = root.windows.find(x => x.pid === root.wantPid); if (w) root.target = w.id; root.wantPid = 0 }
        if (root.pendingFocused) root.menuForFocused()
        if (root.pendingPointer) root.openAtPointer(root.pendingHeld)
    }
    onReadingChanged: if (!reading) { ready = false; target = ""; raw = [] }
    Process {
        id: watch
        running: root.reading && !Debug.off("scan")
        stdinEnabled: true                  // "now": a reading at once (the pointer's place for the middle button)
        command: [Quickshell.shellPath("bin/zoria-helper"), "scan", "watch", root.backend].concat(root.appIds)
        stdout: SplitParser { onRead: line => root.parse(line) }
    }
    // the window list changed under a running names-mode reading: start it again with the new ids
    onAppIdsChanged: if (watch.running) { watch.running = false; again.restart() }
    Timer { id: again; interval: 50; onTriggered: watch.running = Qt.binding(() => root.reading && !Debug.off("scan")) }
}
