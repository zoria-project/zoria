// Desktop actions belong to the user, independently of the current look.

pragma Singleton
import QtQuick
import Quickshell
import qs.config

Singleton {
    id: root
    // [{ label, run: function } | { label, action: "ui:launcher" } | null (a separator)]
    property var items: []
    property real x: 0
    property real y: 0
    property var screen: null
    property string owner: ""                 // who opened it ("session": the panel's action button), for its pressed look
    readonly property bool shown: items.length > 0

    function open(list, px, py, scr, who) { x = px; y = py; screen = scr || null; owner = who || ""; items = list }
    function close() { items = []; owner = "" }
    // The choice runs a moment after the menu has closed: while the menu holds the keyboard, the compositor gives the
    // focus back to the old window when it goes, which undid "bring this window to the front".
    property var chosen: null
    function activate(entry) {
        close()
        chosen = entry || null
        if (chosen) later.restart()
    }
    Timer {
        id: later
        interval: 80
        onTriggered: {
            const e = root.chosen
            root.chosen = null
            if (!e) return
            if (e.run) e.run()
            else if (e.action) Shortcuts.run(e.action)
        }
    }

    function title(w) { const t = String(w.id.title || w.cls || "window"); return t.length > 44 ? t.slice(0, 43) + "…" : t }
    function recent() { const l = Windows.byRecency(Windows.windows); return l.length ? l[0] : null }
    function windowEntries(mark) {
        return Windows.byRecency(Windows.windows).map(w => ({
            label: (mark && Windows.isMinimized(w.id) ? "[" + title(w) + "]" : title(w)), run: () => Windows.activate(w.id) }))
    }
    function terminal() { return { label: "", run: () => Quickshell.execDetached(["sh", "-c", Config.terminal]) } }

    // the actions of one window: the right click on a task button
    function windowMenu(w) {
        return [
            { label: Windows.isMinimized(w.id) ? "Show" : "Minimize", run: () => { if (Windows.isMinimized(w.id)) Windows.activate(w.id); else Windows.minimize(w.id) } },
            { label: w.id.maximized ? "Unmaximize" : "Maximize", run: () => { w.id.maximized = !w.id.maximized } },
            null,
            { label: "Close", run: () => Windows.closeWindow(w.id) }
        ]
    }

    // the session: what the panel's action button and a session key offer
    function session() {
        const out = [{ label: "Lock Screen", run: () => Compositor.lock() }, { label: "Suspend", run: () => Compositor.suspend() }]
        if (Compositor.canHibernate) out.push({ label: "Hibernate", run: () => Compositor.hibernate() })
        return out.concat([null, { label: "Log Out", run: () => Compositor.logout() },
                           { label: "Restart", run: () => Quickshell.execDetached(["systemctl", "reboot"]) },
                           { label: "Shut Down", run: () => Quickshell.execDetached(["systemctl", "poweroff"]) }])
    }

    readonly property var desktopChoices: [
        { key: "terminal", label: "New Terminal" },
        { key: "workspaceTerminal", label: "Desktop Terminal…" },
        { key: "launcher", label: "Applications…" },
        { key: "separator", label: "Separator" },
        { key: "settings", label: "Settings…" },
        { key: "admin", label: "System Administration…" },
        { key: "reload", label: "Reload Shell" },
        { key: "arrange", label: "Edit Desktop…" },
        { key: "edit", label: "Edit Desktop Menu…" },
        { key: "files", label: "Home Folder" },
        { key: "penguins", label: "Penguins" },
        { key: "hide", label: "Hide Last Window" },
        { key: "close", label: "Close Last Window" },
        { key: "windows", label: "List Open Windows" },
        { key: "workspaces", label: "Workspaces…" },
        { key: "lock", label: "Lock Screen" }
    ].concat(Panels.all.filter(p => p.key !== "cfg").map(p => ({ key: "panel:" + p.key, label: p.label })))

    readonly property var desktopOrder: {
        const keys = desktopChoices.map(c => c.key)
        const items = (Array.isArray(Config.desktopMenuItems) ? Config.desktopMenuItems : [])
            .map(k => k === "pin" ? "workspaceTerminal" : k)
            .filter((k, i, all) => keys.includes(k) && all.indexOf(k) === i)
        if (WorkspaceTerms.has(KWin.current) && !items.includes("workspaceTerminal")) items.unshift("workspaceTerminal")
        return items
    }
    function desktop(button) {
        if (button === Qt.MiddleButton && Config.desktopMiddleWindows) {
            const wins = windowEntries(true)
            return wins.length ? wins : [{ label: "No windows", run: () => {} }]
        }
        if (button !== Qt.RightButton) return []
        const out = []
        let split = false
        for (const key of desktopOrder) {
            if (key === "separator") { split = out.length > 0; continue }
            const label = desktopChoices.find(c => c.key === key).label
            let rows = []
            if (key === "workspaceTerminal") {
                const workspace = KWin.current
                if (Compositor.nativeSession) rows = [{ label, run: () => WorkspaceTerms.menu(workspace, root.x, root.y, root.screen) }]
            }
            else if (key === "terminal") rows = [Object.assign(terminal(), { label })]
            else if (key === "launcher") rows = [{ label, action: "ui:launcher" }]
            else if (key === "admin") rows = [{ label, action: "ui:admin" }]
            else if (key === "reload") rows = [{ label, action: "ui:reload" }]
            else if (key === "settings") rows = [{ label, run: () => Settings.openDomain("PRESETS") }]
            else if (key === "arrange") rows = [{ label, run: () => DeskWidgets.enter(root.screen ? root.screen.name : "") }]
            else if (key === "edit") rows = [{ label, run: () => Settings.openDomain("WORKSPACES") }]
            else if (key === "files") rows = [{ label, run: () => Icons.openFolder(Quickshell.env("HOME")) }]
            else if (key === "penguins") { if (Penguins.built) rows = [{ label: Config.penguins ? "Call the Penguins In" : "Let the Penguins Out", run: () => Penguins.toggle() }] }
            else if (key === "windows") rows = windowEntries(true)
            else if (key === "workspaces") rows = [{ label, action: "ui:workspaces" }]
            else if (key === "lock") rows = [{ label, run: () => Compositor.lock() }]
            else if (key === "hide" || key === "close") {
                const w = recent()
                if (w) rows = [{ label, run: () => key === "hide" ? Windows.minimize(w.id) : Windows.closeWindow(w.id) }]
            } else if (key.startsWith("panel:")) {
                const name = key.slice(6)
                if (!Panels.off(name)) rows = [{ label, run: () => Panels.toggle(name) }]
            }
            if (!rows.length) continue
            if (split) out.push(null)
            split = false
            out.push(...rows)
        }
        return out
    }
    // a double click on the bare desktop, where one click does nothing: the rabbit comes there (DesktopHare.qml)
    signal called(real x, var scr)
    function desktopCall(x, scr) { if (Config.desktopLeftClick !== "edit" && !desktop(Qt.LeftButton).length) called(x, scr) }
    function desktopClick(button, px, py, scr) {
        // a left click on the empty desktop arranges it (ROADMAP Open work 7.1)
        if (button === Qt.LeftButton && Config.desktopLeftClick === "edit" && Compositor.nativeSession) {
            close()
            DeskWidgets.enter(scr ? scr.name : "")
            return
        }
        const list = desktop(button)
        if (list.length) open(list, px, py, scr)
        else close()
    }
}
