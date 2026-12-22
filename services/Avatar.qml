// Avatar.qml — who is sitting here: your picture and your name, for the greeting in CONTROL, the launcher and settings.
// The picture is the one you chose (Config.avatar, kept outside presets), else ~/.face, ~/.face.icon or the account's
// (AccountsService); with none, your initial on a disc. The name is the first word of the account's full name, else the
// login name. Choosing a picture opens the crop (modules/help/AvatarCrop.qml): the square you frame is kept as the shell's
// own copy in its state folder, so the original stays as it is and may move (scripts/avatar.sh). Cancelling either step
// changes nothing.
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
    readonly property string host: hostname.text().trim()
    readonly property var facts: [["LOGIN", user], ["HOST", host], ["UP", SysMon.uptime > 0 ? SysMon.fmtUptime(SysMon.uptime) : ""]].filter(f => f[1] !== "")
    FileView { id: hostname; path: "/proc/sys/kernel/hostname"; blockLoading: true; printErrors: false }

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
    function pick() { if (!picker.running && !cropping) picker.running = true }

    // ---- the crop: a picture waiting to be framed (ROADMAP 44). `candidate` is the file, shown by AvatarCrop; frame()
    // keeps the square given in the picture's own pixels; cancelCrop() leaves everything as it was.
    property string candidate: ""
    property int candidateW: 0
    property int candidateH: 0
    readonly property bool cropping: candidate !== "" && candidateW > 0 && candidateH > 0
    function offer(file) {                                   // a file to frame (from the dialog, a script or a test)
        const f = expand(file)
        if (f === "") return
        status = ""
        candidateW = 0; candidateH = 0
        candidate = f
        sizer.command = ["sh", script, "size", f]
        sizer.running = true
    }
    function frame(x, y, side) {
        if (!cropping || cropper.running) return
        cropper.command = ["sh", script, "crop", candidate, String(Math.round(x)), String(Math.round(y)), String(Math.round(side))]
        cropper.running = true
    }
    function cancelCrop() { candidate = ""; candidateW = 0; candidateH = 0 }
    Process {
        id: sizer
        stdout: StdioCollector {
            onStreamFinished: {
                const p = text.trim().split(/\s+/).map(Number)
                if (p.length === 2 && p[0] > 0 && p[1] > 0) { root.candidateH = p[1]; root.candidateW = p[0] }
                else root.cancelCrop()
            }
        }
        stderr: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim() }
    }
    Process {
        id: cropper
        stdout: StdioCollector {
            onStreamFinished: {
                const f = text.trim()
                if (f !== "") { Settings.set(root.item(), f); root.status = ""; root.cancelCrop() }
            }
        }
        stderr: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim() }
    }

    Connections { target: Config; function onAvatarChanged() { root.refresh() } }
    Component.onCompleted: { refresh(); names.running = true }

    Process {
        id: finder
        stdout: StdioCollector {
            onStreamFinished: {
                root.path = text.trim().split("\n")[0] || ""
                lockFace.running = false
                lockFace.command = ["sh", root.script, "lockface", root.path]
                lockFace.running = true
            }
        }
    }
    Process { id: lockFace }                                  // the same picture for hyprlock's screen
    Process {
        id: names
        command: ["sh", "-c", "getent passwd \"$USER\" | cut -d: -f5 | cut -d, -f1"]
        stdout: StdioCollector { onStreamFinished: root.realName = text.trim() }
    }
    Process {
        id: picker
        command: ["sh", root.script, "pick"]
        property string said: ""
        stdout: StdioCollector { onStreamFinished: { const f = text.trim(); if (f !== "") root.offer(f) } }
        stderr: StdioCollector { onStreamFinished: picker.said = text.trim() }
        // only the script's own word that there is no dialog to ask with (exit 2) is for the user; a dialog closed
        // without a choice (exit 1) says nothing, and whatever a toolkit printed on the way is never shown
        onExited: code => { root.status = code === 2 ? (said.split("\n").pop() || "no file dialog") : ""; said = "" }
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
