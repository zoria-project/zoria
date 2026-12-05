// Menus.qml — the context menu (modules/desktop/ContextMenu.qml) and what a click on the empty desktop opens in it.
// Hyprland and Wayfire have no root menu of their own, so the shell's desktop layer takes the click (labwc keeps its
// native one). Which buttons do what follows Config.rootMenu, not the preset's name:
//   desktop      right: terminal, applications, settings
//   workstation  right: the desktop menu; middle: the window list (the Xfce desktop)
//   plan9        right: New, Hide, Delete and the windows, the hidden ones among them (rio's button-3 menu)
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

    function desktop(button) {
        const kind = Config.rootMenu
        const right = button === Qt.RightButton, middle = button === Qt.MiddleButton
        const term = l => Object.assign(terminal(), { label: l })
        if (kind === "plan9") {
            if (!right) return []
            const w = recent()
            const out = [term("New")]
            if (w) out.push({ label: "Hide", run: () => Windows.minimize(w.id) }, { label: "Delete", run: () => Windows.closeWindow(w.id) })
            const wins = windowEntries(true)
            return wins.length ? out.concat([null], wins) : out
        }
        if (kind === "workstation") {
            if (middle) {
                const wins = windowEntries(true)
                return wins.length ? wins : [{ label: "No windows", run: () => {} }]
            }
            if (!right) return []
            return [term("Open Terminal Here"), { label: "Applications…", action: "ui:launcher" }, null,
                    { label: "Desktop Settings…", run: () => Settings.openDomain("PRESETS") }, { label: "System Administration…", action: "ui:admin" }, { label: "Window List", run: () => Panels.toggle("windows") }]
        }
        if (kind === "desktop" && right)
            return [term("New Terminal"), { label: "Applications…", action: "ui:launcher" }, null,
                    { label: "Settings…", run: () => Settings.openDomain("PRESETS") }, { label: "System Administration…", action: "ui:admin" }, { label: "Reload Shell", action: "ui:reload" }]
        return []
    }
    function desktopClick(button, px, py, scr) {
        const list = desktop(button)
        if (list.length) open(list, px, py, scr)
        else close()
    }
}
