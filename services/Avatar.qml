// Avatar.qml — who is sitting here: your picture and your name, for the greeting in CONTROL, the launcher and settings.
// The picture is the one you chose (Config.avatar, kept outside presets), else ~/.face, ~/.face.icon or the account's
// (AccountsService); with none, your initial on a disc. The name is the first word of the account's full name, else the
// login name. Choosing a picture copies it into the shell's state folder, so the original may move (scripts/avatar.sh).
//   qs ipc call action avatar /path/to/picture.png        ("" goes back to the automatic picture)
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    readonly property string home: Quickshell.env("HOME") || ""
    readonly property string user: Quickshell.env("USER") || ""
    readonly property string script: Quickshell.shellPath("scripts/avatar.sh")
    property string realName: ""
    readonly property string name: realName !== "" ? realName.split(/\s+/)[0] : user.charAt(0).toUpperCase() + user.slice(1)
    readonly property string initial: (name || "?").charAt(0).toUpperCase()
    property string path: ""                                  // the picture in use ("" = the initial)
    readonly property string source: path !== "" ? "file://" + path : ""
    readonly property bool chosen: Config.avatar !== ""
    property string status: ""

    function expand(p) {
        const t = String(p || "").trim()
        return t === "~" ? home : t.startsWith("~/") ? home + t.slice(1) : t
    }
    function refresh() {
        if (finder.running) finder.running = false
        finder.command = ["sh", script, "find", expand(Config.avatar)]
        finder.running = true
    }
    function item() { return Settings.schema.find(i => i.target === "config" && i.key === "avatar") }
    function set(file) {                                     // keep a copy of this picture and use it ("" = automatic)
        const f = expand(file)
        if (f === "") { clear(); return }
        keeper.command = ["sh", script, "keep", f]
        keeper.running = true
    }
    function clear() { Settings.set(item(), ""); status = "" }
    function pick() { if (!picker.running) picker.running = true }

    Connections { target: Config; function onAvatarChanged() { root.refresh() } }
    Component.onCompleted: { refresh(); names.running = true }

    Process {
        id: finder
        stdout: StdioCollector { onStreamFinished: root.path = text.trim().split("\n")[0] || "" }
    }
    Process {
        id: names
        command: ["sh", "-c", "getent passwd \"$USER\" | cut -d: -f5 | cut -d, -f1"]
        stdout: StdioCollector { onStreamFinished: root.realName = text.trim() }
    }
    Process {
        id: picker
        command: ["sh", root.script, "pick"]
        stdout: StdioCollector { onStreamFinished: { const f = text.trim(); if (f !== "") root.set(f) } }
        stderr: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim() }
    }
    Process {
        id: keeper
        stdout: StdioCollector {
            onStreamFinished: {
                const f = text.trim()
                if (f !== "") { Settings.set(root.item(), f); root.status = "" }
            }
        }
        stderr: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim() }
    }
}
