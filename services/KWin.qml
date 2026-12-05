// KWin.qml — KWin virtual desktops and shortcuts over D-Bus (scripts/kwin.sh).
// Reactive: dbus-monitor listens for VirtualDesktopManager signals.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Hyprland

Singleton {
    id: root
    property int current: 1
    property int count: 4

    function refresh() { if (!stateProc.running) stateProc.running = true }
    function switchTo(n) { Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/kwin.sh"), "switch", String(n)]); later.restart() }
    function shortcut(name) { Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/kwin.sh"), "shortcut", name]) }
    // Super+W, the windows side by side; Super+G, the desktops as a grid; Super+D, the bare desktop and back.
    // Wayfire has all of it built in (scale, expo); labwc and Hyprland get the shell's own panels.
    function wf(method) { Quickshell.execDetached([Quickshell.shellPath("bin/revish-helper"), "wf", method]) }
    function overview() { if (Compositor.wayfire) wf("scale/toggle"); else if (Compositor.nativeSession) Panels.toggle("windows"); else shortcut("Overview") }
    function grid() { if (Compositor.wayfire) wf("expo/toggle"); else if (Compositor.nativeSession) Ui.toggleWorkspaces(); else shortcut("Grid View") }
    property var hiddenForDesktop: []      // the windows the last "show desktop" put away, to bring back on the next
    function showDesktop() {
        if (!Compositor.nativeSession) { shortcut("Show Desktop"); return }
        const back = hiddenForDesktop.filter(w => Windows.native(w) && Windows.isMinimized(w))
        if (back.length > 0 && !Windows.nativeWindows.some(w => !Windows.isMinimized(w) && shown(w))) {
            hiddenForDesktop = []
            for (const w of back) Windows.activate(w)
            return
        }
        const up = Windows.nativeWindows.filter(w => !Windows.isMinimized(w) && shown(w))
        hiddenForDesktop = up
        for (const w of up) Windows.minimize(w)
    }
    function shown(w) { return !String(w.title || "").endsWith("\u200b") }      // not the shell's own floating panels

    Process {
        id: stateProc
        command: ["sh", Quickshell.shellPath("scripts/kwin.sh"), "state"]
        stdout: StdioCollector {
            onStreamFinished: {
                for (const line of text.split("\n")) {
                    const p = line.trim().split(" ")
                    if (p[0] === "CUR") root.current = Number(p[1]) || 1
                    if (p[0] === "COUNT") root.count = Math.max(1, Number(p[1]) || 1)
                }
            }
        }
    }

    Process {
        id: monitor
        running: !Compositor.nativeSession && !Debug.off("dbus")
        command: ["dbus-monitor", "--session", "type='signal',interface='org.kde.KWin.VirtualDesktopManager'"]
        stdout: SplitParser {
            onRead: data => { if (data.indexOf("member=") >= 0) later.restart() }
        }
        onExited: if (!Compositor.nativeSession) restartMonitor.start()
    }

    // labwc: the ext-workspace client stays connected and prints the state on every change, so the workspace in front is
    // known at once (the dock's per-workspace list and services/LabwcWindows.qml depend on it), not at the next poll
    Process {
        id: labwcWatch
        running: Compositor.labwc && !Debug.off("workspaces")
        command: [Quickshell.shellPath("bin/revish-workspaces"), "watch"]
        stdout: SplitParser {
            onRead: line => {
                const p = line.trim().split(" ")
                if (p[0] === "CUR") root.current = Number(p[1]) || 1
                if (p[0] === "COUNT") root.count = Math.max(1, Number(p[1]) || 1)
            }
        }
        onExited: if (Compositor.labwc) restartWatch.start()
    }
    Timer { id: restartWatch; interval: 3000; onTriggered: labwcWatch.running = true }

    // Wayfire: the same, one listening process (bin/revish-helper wf state-watch) instead of a new process every second
    Process {
        id: wayfireWatch
        running: Compositor.wayfire && !Debug.off("workspaces")
        command: [Quickshell.shellPath("bin/revish-helper"), "wf", "state-watch"]
        stdout: SplitParser {
            onRead: line => {
                const p = line.trim().split(" ")
                if (p[0] === "CUR") root.current = Number(p[1]) || 1
                if (p[0] === "COUNT") root.count = Math.max(1, Number(p[1]) || 1)
            }
        }
        onExited: if (Compositor.wayfire) restartWayfire.start()
    }
    Timer { id: restartWayfire; interval: 3000; onTriggered: wayfireWatch.running = true }

    // Hyprland says which workspace is in front (Quickshell.Hyprland): the pager moves with the switch, not up to a
    // second later, and nothing is polled. The count still comes from the preset's places (kwin.sh state).
    Connections {
        target: Compositor.hyprland ? Hyprland : null
        function onFocusedWorkspaceChanged() {
            const w = Hyprland.focusedWorkspace
            if (w && w.id > 0) root.current = w.id
        }
    }
    readonly property bool evented: Compositor.hyprland || labwcWatch.running || wayfireWatch.running

    Timer { id: later; interval: 150; onTriggered: root.refresh() }
    Timer { id: restartMonitor; interval: 5000; onTriggered: monitor.running = true }
    // a slow safety read where events tell the changes; every second only where nothing does
    Timer { interval: Compositor.nativeSession && !root.evented ? 1000 : 10000; running: true; repeat: true; triggeredOnStart: true; onTriggered: root.refresh() }
}
