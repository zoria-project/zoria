// AdminTerm.qml — bridge between shell actions and the native QML PTYs shown
// inside AdminPanel. No parked window, geometry scripts or tmux are involved.
pragma Singleton
import QtQuick
import Quickshell
import qs.config

Singleton {
    id: root

    signal panelFocusRequested()

    readonly property string userShell: String(Quickshell.env("SHELL") || "/bin/sh")
    readonly property string userShellName: userShell.split("/").pop()
    property string session: "user"
    property var bridge: null
    readonly property bool available: Config.adminEmbeddedTerminal && bridge !== null

    function q(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'" }
    readonly property bool posixShell: /^(bash|zsh|sh|dash|ksh|mksh)$/.test(userShellName)
    function forShell(cmd) {
        if (posixShell) return cmd
        const posixOnly = /(^|[\s;&|(])(then|do|done|fi|esac|elif)(\s|;|$)|\$\(\(|\$\{|`|<\(|<<|\bfor\s+\w+\s+in\b.*;\s*do\b|\[\[/
        return posixOnly.test(cmd) ? "sh -c " + q(cmd) : cmd
    }

    function registerBridge(item) { bridge = item }
    function unregisterBridge(item) { if (bridge === item) bridge = null }

    function switchTo(name) {
        session = name === "log" ? "log" : "user"
        if (bridge) bridge.focusCurrent()
    }
    function focusPanel() { panelFocusRequested() }
    function send(name, cmd, raw) {
        if (!available) return false
        bridge.send(name, raw ? cmd : forShell(cmd))
        return true
    }
    function run(name, cmd, done, raw) {
        if (!available) return false
        bridge.run(name, raw ? cmd : forShell(cmd), done || null)
        return true
    }
    function interrupt() { if (bridge) bridge.interrupt(session) }
    function clear() { if (bridge) bridge.clear(session) }
    function exitIdle() {} // closing Admin keeps both shell sessions and scrollback alive

    // Compatibility facade for callers that previously addressed the parked window.
    readonly property QtObject tty: QtObject {
        readonly property string status: root.bridge ? "ready" : "starting"
        function focus() { if (root.bridge) root.bridge.focusCurrent() }
        function hide() {}
        function show(rect, giveFocus) { if (giveFocus) focus() }
        function move(rect) {}
    }
}
