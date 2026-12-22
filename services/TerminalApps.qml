// TerminalApps.qml — terminal programs as applications of their own (Settings → Apps → Terminal apps): the list, and
// switching one on or off (tools/helper/tapps.cpp). Their windows share one look, written with every preset.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    property var list: []                       // [{ id, name, comment, icon, on, own }]
    property bool loaded: false
    property bool terminal: true                // Alacritty is there to draw them
    property string status: ""
    property int added: 0                       // counts up when one was added: the form is emptied
    readonly property string helper: Quickshell.shellPath("bin/zoria-helper")

    function refresh() { if (!lister.running) lister.running = true }
    function look() { Quickshell.execDetached([helper, "tapps", "look"].concat(TerminalTheme.seeds.map(String), [Theme.terminalFont])) }
    function set(app, on) { act([on ? "on" : app.own ? "remove" : "off", app.id]) }
    function add(name, command) { act(["add", name, command]) }
    function act(args) {
        if (actor.running) return
        status = ""
        look()
        actor.what = args[0]
        actor.command = [helper, "tapps"].concat(args)
        actor.running = true
    }

    Process {
        id: lister
        command: [root.helper, "tapps", "list"]
        stdout: StdioCollector {
            onStreamFinished: {
                try { const d = JSON.parse(text); root.list = d.apps; root.terminal = d.terminal; root.loaded = true }
                catch (e) { root.status = "The programs could not be listed." }
            }
        }
    }
    Process {
        id: actor
        property string what: ""
        onExited: code => { if (code === 0 && what === "add") root.added++; root.refresh() }
        stderr: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim().replace(/^zoria-helper tapps: /, "") }
    }
}
