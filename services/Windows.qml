// Windows.qml — open KWin windows through kdotool (scripts/windows.sh).
// Window classes never change, so each one is fetched once and cached.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import qs.config

Singleton {
    id: root

    property bool available: true        // false = kdotool not installed
    property var activeId: Compositor.nativeSession ? ToplevelManager.activeToplevel : ""
    property var ids: []
    property string scope: ""            // "desktop <n>" or "global"
    property var classes: ({})           // id -> window class
    property var titles: ({})            // id -> title (fetched on demand)
    property bool watchGeometry: false   // set by the dock in "dodge" mode
    property var activeGeom: null        // { id, x, y, w, h } of the focused window

    // shell surfaces and helpers that should never show up in the dock
    readonly property var ignored: [
        "plasmashell", "org.kde.plasmashell", "quickshell", "org.quickshell",
        "kwin", "kwin_wayland", "krunner", "org.kde.krunner",
        "xwaylandvideobridge", "org.kde.xwaylandvideobridge",
        "polkit-kde-authentication-agent-1", "org.kde.polkit-kde-authentication-agent-1",
        "org.kde.kded6", "zoria-admin-term", "ksmserver-logout-greeter", "org.kde.ksmserver-logout-greeter"
    ]

    readonly property var nativeWindows: ToplevelManager.toplevels.values
    function native(id) { return nativeWindows.find(w => w === id) }
    // Keep `windows` stable across title changes (e.g. Spotify changing track): only emit when the actual
    // set/order of tracked windows or their classes changes, so the dock and task strip never flicker.
    readonly property var rawWindows: Compositor.nativeSession ? nativeWindows.filter(w => root.ignored.indexOf(w.appId.toLowerCase()) < 0 && !w.title.endsWith("\u200b")).map(w => ({ id: w, cls: w.appId.toLowerCase() })) : ids
        .map(id => ({ id: id, cls: String(classes[id] || "").toLowerCase() }))
        .filter(w => w.cls !== "" && ignored.indexOf(w.cls) < 0 && !w.cls.startsWith("zoria-admin-") && w.cls !== "dragnet")
    property var windows: []
    function syncWindows() {
        const next = rawWindows
        if (next.length === windows.length && next.every((w, i) => w.id === windows[i].id && w.cls === windows[i].cls)) return
        windows = next
    }
    onRawWindowsChanged: syncWindows()

    // What the dock and the task strip list. With "this desktop only" on, Hyprland's or Wayfire's own IPC (which, unlike
    // the standard window-list protocol, know each window's workspace) narrows it to the workspace in front; on labwc,
    // which does not tell, services/LabwcWindows.qml learns it from activation. The window list panel (TASKS) is not
    // the dock: it uses `windows`.
    readonly property var rawDockWindows: frontSource && Config.dockPerDesktop ? windows.filter(w => frontSource.onFront(w.id)) : windows
    property var dockWindows: []
    property var arrival: new Map()                 // window -> its number in the order of coming (not bound to: plain bookkeeping)
    property int arrivals: 0
    function syncDockWindows() {
        // In the order the windows came, whatever order the compositor lists them in now (some list the one in front
        // first: a click on an application then moved it along the dock). A window keeps its place until it closes,
        // also while it is on another workspace; a new one goes to the end.
        const all = new Set(windows.map(w => w.id))
        for (const id of Array.from(arrival.keys())) if (!all.has(id)) arrival.delete(id)
        for (const w of windows) if (!arrival.has(w.id)) arrival.set(w.id, ++arrivals)
        const next = rawDockWindows.slice().sort((a, b) => (arrival.get(a.id) || 0) - (arrival.get(b.id) || 0))
        if (next.length === dockWindows.length && next.every((w, i) => w.id === dockWindows[i].id && w.cls === dockWindows[i].cls)) return
        dockWindows = next
    }
    onRawDockWindowsChanged: syncDockWindows()

    // Most-recently-used order (labwc), front = last focused. Used by panels that want
    // recency instead of protocol discovery order (TASKS).
    property var mruOrder: []
    // Window -> workspace, learned passively: the protocol never says which workspace a
    // toplevel is on (see huntWorkspace() below), and actually asking costs one real
    // switch per workspace, which is too disruptive to do eagerly for a whole list. So
    // instead just note the current workspace every time a window naturally becomes
    // active -- free, no switching, and it fills in by itself as you use the desktop.
    // A window nothing has focused since the shell started simply has no entry yet.
    property var workspaceOf: new Map()
    function touchMru(w) {
        if (!w) return
        const idx = mruOrder.indexOf(w)
        const next = idx >= 0 ? mruOrder.slice(0, idx).concat(mruOrder.slice(idx + 1)) : mruOrder.slice()
        next.unshift(w)
        const live = Compositor.nativeSession ? ToplevelManager.toplevels.values : null        // closed windows are let go
        mruOrder = live ? next.filter(x => x === w || live.indexOf(x) >= 0) : next
        if (live) {
            const m = new Map()
            workspaceOf.forEach((ws, x) => { if (live.indexOf(x) >= 0) m.set(x, ws) })
            m.set(w, KWin.current)
            workspaceOf = m
        }
    }
    function byRecency(list) {
        if (!Compositor.nativeSession) return list
        const mru = root.mruOrder
        return list.slice().sort((a, b) => {
            const ia = mru.indexOf(a.id), ib = mru.indexOf(b.id)
            return (ia < 0 ? mru.length : ia) - (ib < 0 ? mru.length : ib)
        })
    }
    Component.onCompleted: { syncWindows(); syncDockWindows(); touchMru(ToplevelManager.activeToplevel) }
    Connections {
        target: ToplevelManager
        function onActiveToplevelChanged() {
            const a = ToplevelManager.activeToplevel
            if (a && root.windows.some(w => w.id === a)) { root.lastReal = a; root.lastRealLost = 0 }
            else if (root.lastRealLost === 0) root.lastRealLost = Date.now()
            root.touchMru(a)
        }
    }

    function script(args) { return ["sh", Quickshell.shellPath("scripts/windows.sh")].concat(args) }
    function refresh() { if (Compositor.nativeSession) return; if (!listProc.running && !Debug.off("windows")) listProc.running = true }
    // Minimise and restore. Hyprland keeps no such state: there a minimised window sits on a hidden special workspace
    // and services/HyprWindows.qml (loaded in a Hyprland session only) moves it out and back.
    LazyLoader { id: hyprLoader; active: Compositor.hyprland; source: "HyprWindows.qml" }
    readonly property var hypr: hyprLoader.item
    LazyLoader { id: wayfireLoader; active: Compositor.wayfire; source: "WayfireWindows.qml" }
    readonly property var wayfire: wayfireLoader.item
    LazyLoader { id: labwcLoader; active: Compositor.labwc; source: "LabwcWindows.qml" }
    // who can tell a window's workspace: Hyprland's or Wayfire's IPC, or on labwc what the shell has seen
    readonly property var frontSource: hypr || wayfireLoader.item || labwcLoader.item
    readonly property bool knowsWorkspaces: !Compositor.nativeSession || !!frontSource   // KWin: kdotool lists per desktop
    // the workspace a window is on, as the compositor names it ("" = not known); the window list sets wantPlaces
    // while it is open so that nothing is asked otherwise
    function workspaceLabel(w) {
        if (!w) return ""
        if (frontSource) return frontSource.workspaceLabel(w)
        return workspaceOf.has(w) ? String(workspaceOf.get(w)) : ""
    }
    // the ones on the workspace in front, minimised ones too; where nobody can tell a window's workspace, all of them
    function here(list) { return frontSource ? list.filter(w => frontSource.onFront(w.id)) : list }
    property var tasksFrom: null               // the window TASKS was opened from (it is not offered there)
    // The window you were in a moment ago: a list that opens takes the focus itself (on Hyprland and Wayfire the
    // active window is then none, or the list's own), so "where you are" is the last real window, if it lost the
    // focus only just now. On an empty workspace it lost it long ago, and nothing is "where you are".
    property var lastReal: null
    property double lastRealLost: 0
    function whereYouAre() {
        const a = Compositor.nativeSession ? ToplevelManager.activeToplevel : activeId
        if (a && windows.some(w => w.id === a)) return a
        return lastReal && windows.some(w => w.id === lastReal) && Date.now() - lastRealLost < 700 ? lastReal : null
    }
    property bool wantPlaces: false
    onWantPlacesChanged: if (frontSource) frontSource.wantPlaces = wantPlaces
    onFrontSourceChanged: if (frontSource) frontSource.wantPlaces = wantPlaces
    function isMinimized(w) { return !!w && (hypr ? hypr.minimized(w) : !!w.minimized) }
    function activate(id) {
        if (Compositor.nativeSession) {
            const w = native(id)
            if (w) {
                if (hypr && hypr.minimized(w)) { hypr.restore(w); return }
                w.minimized = false
                w.activate()
                // Only labwc lacks compositor IPC for a window's workspace; Wayfire jumps directly via IPC and Hyprland natively.
                if (Compositor.wayfire && wayfire) wayfire.focus(w)
                else if (hypr) hypr.focus(w)                 // Hyprland ignores the list's own request: asked by address
                else if (Compositor.labwc) huntWorkspace(w)
            }
            return
        }
        Quickshell.execDetached(script(["activate", id]))
        soon.restart()
    }
    // The foreign-toplevel protocol does not expose which workspace a toplevel is on
    // (integrations/labwc/README.md), so activate() alone raises it without ever
    // bringing its workspace into view. Step through workspaces until the toplevel
    // reports itself activated there, then stop; give up and return home if none do.
    function huntWorkspace(w) {
        if (w.activated) return
        workspaceHunt.target = w
        workspaceHunt.home = KWin.current
        workspaceHunt.tried = 0
        workspaceHunt.restart()
    }
    Timer {
        id: workspaceHunt
        property var target: null
        property int home: 1
        property int tried: 0
        interval: 260
        onTriggered: {
            if (!target) return
            if (target.activated) { target = null; return }
            tried++
            if (tried > KWin.count) { KWin.switchTo(home); target = null; return }
            KWin.switchTo(tried)
            restart()
        }
    }

    function minimize(id) { if (Compositor.nativeSession) { const w = native(id); if (w) { if (!hypr || !hypr.minimize(w)) w.minimized = true }; return }; Quickshell.execDetached(script(["minimize", id])); soon.restart() }
    // raise the window of the app that sent a notification — apps cannot do it themselves
    // on Wayland without an activation token, so "View"/"Open" actions seemed dead
    function focusApp(names) {
        names = names.filter(n => !!n)      // an empty name is a part of every other: it raised whichever window came first
        if (Compositor.nativeSession) { const w = nativeWindows.find(w => names.some(n => w.appId.toLowerCase().includes(n.toLowerCase()))); if (w) root.activate(w); return }
        const list = names.filter(n => !!n).map(n => String(n))
        if (list.length === 0) return
        // expand "org.kde.dolphin" -> also "dolphin"; "Vesktop" stays as is
        const all = []
        for (const n of list) { all.push(n); const tail = n.split(".").pop(); if (tail !== n) all.push(tail) }
        Quickshell.execDetached(script(["focus-app"].concat(all)))
        soon.restart()
    }
    // delayed focus that survives its caller: a notification popup is destroyed the moment its
    // action is invoked, so a timer inside the card never fired
    function focusAppSoon(names) {
        focusLater.names = names
        focusLater.restart()
    }
    function closeWindow(id) { if (Compositor.nativeSession) { const w = native(id); if (w) w.close(); return }; Quickshell.execDetached(script(["close", id])); soon.restart() }
    function fetchTitles(list) {
        if (Compositor.nativeSession) { const t = {}; for (const w of nativeWindows) t[w] = w.title; root.titles = t; return }
        if (list.length === 0 || titleProc.running) return
        titleProc.command = script(["titles"].concat(list))
        titleProc.running = true
    }

    Process {
        id: listProc
        command: root.script([Config.dockPerDesktop ? "list-desktop" : "list"])
        stdout: StdioCollector {
            onStreamFinished: {
                if (text.indexOf("NOKDOTOOL") >= 0) { root.available = false; root.ids = []; return }
                root.available = true
                let act = ""
                const list = []
                for (const line of text.split("\n")) {
                    if (line.startsWith("SCOPE ")) root.scope = line.slice(6).trim()
                    else if (line.startsWith("ACTIVE ")) act = line.slice(7).trim()
                    else if (line.startsWith("WIN ")) list.push(line.slice(4).trim())
                }
                root.activeId = act
                root.ids = list

                // prune cache, fetch classes for new windows
                const cache = {}
                for (const id of list) if (root.classes[id] !== undefined) cache[id] = root.classes[id]
                root.classes = cache
                const missing = list.filter(id => cache[id] === undefined)
                if (missing.length > 0 && !classProc.running) {
                    classProc.command = root.script(["class"].concat(missing))
                    classProc.running = true
                }
            }
        }
    }

    Process {
        id: classProc
        stdout: StdioCollector {
            onStreamFinished: {
                const c = Object.assign({}, root.classes)
                for (const line of text.split("\n")) {
                    const i = line.indexOf("\t")
                    if (i > 0) c[line.slice(0, i)] = line.slice(i + 1).trim()
                }
                root.classes = c
            }
        }
    }

    Process {
        id: titleProc
        stdout: StdioCollector {
            onStreamFinished: {
                const t = Object.assign({}, root.titles)
                for (const line of text.split("\n")) {
                    const i = line.indexOf("\t")
                    if (i > 0) t[line.slice(0, i)] = line.slice(i + 1).trim()
                }
                root.titles = t
            }
        }
    }

    Process {
        id: geomProc
        command: root.script(["active-geom"])
        stdout: StdioCollector {
            onStreamFinished: {
                const id = (text.match(/Window\s+(\S+)/) || [])[1]
                const pos = text.match(/Position:\s*(-?\d+)\s*,\s*(-?\d+)/)
                const size = text.match(/Geometry:\s*(\d+)\s*x\s*(\d+)/)
                root.activeGeom = (id && pos && size)
                    ? { id: id, x: Number(pos[1]), y: Number(pos[2]), w: Number(size[1]), h: Number(size[2]) }
                    : null
                if (id && id !== root.activeId) { root.activeId = id; soon.restart() }
            }
        }
    }
    Timer {
        interval: 600
        running: !Compositor.nativeSession && root.watchGeometry && root.available
        repeat: true
        triggeredOnStart: true
        onTriggered: if (!geomProc.running) geomProc.running = true
    }

    Timer { id: soon; interval: 350; onTriggered: root.refresh() }
    Timer {
        id: focusLater
        property var names: []
        interval: 250
        onTriggered: root.focusApp(names)
    }

    // switching desktops changes what the dock should show — refresh right away
    Connections {
        target: KWin
        function onCurrentChanged() { soon.restart() }
    }
    // KWin (kwin/zoria-shortcuts) reports window changes as "windows" events; once they arrive
    // the 2 s kdotool poll (every call injects a script into KWin) drops to a slow safety net
    property bool eventDriven: false
    function kwinEvent() { eventDriven = true; soon.restart() }
    Timer {
        interval: root.eventDriven ? 30000 : 2000
        running: !Compositor.nativeSession && !Debug.off("windows")
        repeat: true
        triggeredOnStart: true
        onTriggered: root.refresh()
    }
}
