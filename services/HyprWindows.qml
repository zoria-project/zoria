// HyprWindows.qml — minimise and restore on Hyprland, which has no such state of its own.
// A minimised window lives on the hidden special workspace "special:minimized" (where the title bar's minimise button
// sends it, revish-helper's Hyprland adapter). The foreign-toplevel protocol knows nothing of that: asking it to activate such
// a window only opens the special workspace over the desktop. So services/Windows.qml asks here first: is this window
// minimised, put it away, bring it back to the workspace in front.
// Loaded only in a Hyprland session (it talks to Hyprland's IPC). Hyprland takes dispatchers as Lua expressions when its
// config is hyprland.lua and in the classic form when it is hyprland.conf; scripts/hypr-dispatch.sh is the one place that tells which.
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io

Scope {
    id: root
    readonly property string hidden: "special:minimized"
    property bool lua: false
    Process {
        running: true
        command: ["sh", Quickshell.shellPath("scripts/hypr-dispatch.sh"), "--is-lua"]
        onExited: code => root.lua = code === 0
    }

    // Where the windows are, for the dock's "dodge": Hyprland tells a window's place only when asked, and a window dragged
    // by the mouse sends no event, so while a dock wants to know (`watch`) the list is asked for again a few times a second.
    property bool watch: false
    property bool snowWatch: false
    property int asked: 0
    Timer { interval: 600; running: root.watch || root.snowWatch; repeat: true; triggeredOnStart: true; onTriggered: { Hyprland.refreshToplevels(); root.asked++ } }
    readonly property var frontRects: {
        if (!watch && !snowWatch) return []
        asked
        const rects = []
        for (const t of Hyprland.toplevels.values) {
            const o = t.lastIpcObject
            if (!o || !o.at || !o.size || !t.workspace || t.workspace.name === hidden) continue
            if (String(t.title || "").endsWith("\u200b")) continue
            if (!t.monitor || !t.monitor.activeWorkspace || t.workspace.id !== t.monitor.activeWorkspace.id) continue
            rects.push({ x: o.at[0], y: o.at[1], w: o.size[0], h: o.size[1] })
        }
        return rects
    }
    // does a window on the workspace in front of that screen cover any of this rectangle (the screen's own coordinates)?
    function covers(sx, sy, x, y, w, h) {
        const gx = sx + x, gy = sy + y
        return frontRects.some(r => r.x < gx + w && r.x + r.w > gx && r.y < gy + h && r.y + r.h > gy)
    }

    function top(w) { return w ? (Hyprland.toplevels.values.find(t => t.wayland === w) || null) : null }
    // On the workspace in front, or minimised (the hidden workspace is not "in front" but a minimised window must stay
    // reachable from the dock wherever you are). A window this does not know yet counts as present.
    function onFront(w) {
        const t = top(w)
        if (!t || !t.workspace) return true
        return t.workspace.name === hidden || (!!Hyprland.focusedWorkspace && t.workspace.id === Hyprland.focusedWorkspace.id)
    }
    // the workspace a window is on, by its name (the window list shows it); a minimised one sits on the hidden one
    property bool wantPlaces: false
    function workspaceLabel(w) {
        const t = top(w)
        if (!t || !t.workspace) return ""
        return t.workspace.name === hidden ? "" : String(t.workspace.name || t.workspace.id)
    }
    function address(t) { const a = String(t.address); return a.startsWith("0x") ? a : "0x" + a }
    function minimized(w) {
        const t = top(w)
        return !!(t && t.workspace && t.workspace.name === hidden)
    }
    function minimize(w) {
        const t = top(w)
        if (!t) return false
        const a = address(t)
        Hyprland.dispatch(lua ? "hl.dsp.window.move({ workspace = \"" + hidden + "\", follow = false, window = \"address:" + a + "\" })"
                              : "movetoworkspacesilent " + hidden + ",address:" + a)
        return true
    }
    // back to the workspace in front, focused and on top
    // Bring a window to the front, wherever it is. Hyprland does not act on the window list's own "activate" unless
    // misc:focus_on_activate is on (it is off by default), so the shell asks by the window's address: Hyprland goes
    // to its workspace, focuses it and raises it. (Found by tests/zoria_session.py hyprland, 2026-12-10.)
    function focus(w) {
        const t = top(w)
        if (!t) return false
        const a = address(t)
        if (lua) {
            Hyprland.dispatch("hl.dsp.focus({ window = \"address:" + a + "\" })")
            Hyprland.dispatch("hl.dsp.window.alter_zorder({ mode = \"top\", window = \"address:" + a + "\" })")
        } else {
            Hyprland.dispatch("focuswindow address:" + a)
            Hyprland.dispatch("alterzorder top,address:" + a)
        }
        return true
    }
    function restore(w) {
        const t = top(w)
        if (!t) return false
        const a = address(t)
        const here = Hyprland.focusedWorkspace ? Hyprland.focusedWorkspace.id : 1
        if (lua) {
            Hyprland.dispatch("hl.dsp.window.move({ workspace = " + here + ", follow = false, window = \"address:" + a + "\" })")
            Hyprland.dispatch("hl.dsp.focus({ window = \"address:" + a + "\" })")
            Hyprland.dispatch("hl.dsp.window.alter_zorder({ mode = \"top\", window = \"address:" + a + "\" })")
        } else {
            Hyprland.dispatch("movetoworkspacesilent " + here + ",address:" + a)
            Hyprland.dispatch("focuswindow address:" + a)
            Hyprland.dispatch("alterzorder top,address:" + a)
        }
        return true
    }
}
