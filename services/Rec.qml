// Rec.qml — screen recording and GIFs (scripts/record.sh).
// The recorder runs as a child of the shell, so stopping it is just ending the process —
// the script turns that into the SIGINT the recorder needs to close the file properly.
// In a session of ZORIA's own what is recorded is pointed at as for a screenshot (services/ShotPick.qml), and only then
// does anything run; on Plasma the desktop portal asks.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string home: Quickshell.env("HOME") || "~"
    readonly property string tool: Quickshell.shellPath("scripts/record.sh")
    property string backend: ""            // wlroots | gsr | spectacle | none
    readonly property bool available: backend !== "" && backend !== "none"

    property bool active: false
    property string asking: ""             // the picker's token while you choose what to record
    property string file: ""               // what is being written right now
    property string last: ""               // the finished recording
    property double startedAt: 0
    property int elapsed: 0                // seconds
    property string status: ""
    property string pendingFile: ""
    property int pendingExitCode: 0

    function notify(title, body, icon) {
        Quickshell.execDetached(["notify-send", "-a", "RECORDER", "-i", icon || "media-record", String(title), String(body || "")])
    }
    function stamp() {
        const d = new Date()
        function p(n) { return (n < 10 ? "0" : "") + n }
        return d.getFullYear() + p(d.getMonth() + 1) + p(d.getDate()) + "-" + p(d.getHours()) + p(d.getMinutes()) + p(d.getSeconds())
    }
    function fmt(s) {
        const m = Math.floor(s / 60)
        const r = Math.floor(s % 60)
        return m + ":" + (r < 10 ? "0" : "") + r
    }

    // the folder of the settings: inside your home, or a full path (a trailing / or a leading ~/ are the same)
    readonly property string folder: {
        const d = String(Config.recordDir || "Videos").replace(/\/+$/, "")
        return d.startsWith("/") ? d : d === "~" ? home : home + "/" + d.replace(/^~\//, "")
    }
    function start(mode) {
        if (active || asking !== "" || verify.running || pendingFile !== "") return
        if (!available) { notify("no recorder", Compositor.nativeSession ? "install wf-recorder (or gpu-screen-recorder)" : "install gpu-screen-recorder (it goes through the desktop portal, which is what KWin speaks)"); return }
        const m = ["region", "screen", "window"].indexOf(String(mode)) >= 0 ? String(mode) : "region"
        if (backend !== "wlroots") { run(m, ""); return }
        if (m === "screen" && Quickshell.screens.length === 1) { run(m, Quickshell.screens[0].name); return }
        const token = "rec" + Date.now().toString(36)
        asking = token
        if (!ShotPick.begin(token, m === "region" ? "area" : m, "a recording").startsWith("ok")) asking = ""
    }
    Connections {
        target: ShotPick
        function onAnswered(token, what) {
            if (token !== root.asking) return
            root.asking = ""
            const at = what.indexOf(" "), kind = at < 0 ? what : what.slice(0, at), place = at < 0 ? "" : what.slice(at + 1)
            if (kind === "area" || kind === "window" || kind === "screen") root.run(kind === "area" ? "region" : kind, place)
            else root.status = "nothing recorded"
        }
    }
    // place: an output's name for a screen, "x,y WxH" for the rest; "" where the portal asks
    function run(m, place) {
        file = folder + "/zoria-" + stamp() + ".mp4"
        proc.command = ["sh", tool, "run", m, file, String(Config.recordFps), Config.recordAudio ? "1" : "0", place]
        proc.running = true
        active = true
        startedAt = Date.now()
        elapsed = 0
        status = "recording " + m
        // the bar counts the seconds and stops it at a click; a balloon would only be in the recording's first ones
        if (Config.barStyle === "deskpanel") notify("recording", "the same key again, or >rec stop, ends it")
    }
    function stop() {
        if (asking !== "") { ShotPick.drop(asking); asking = ""; status = "nothing recorded"; return }
        if (!proc.running) { active = false; return }
        proc.running = false        // SIGTERM → the script turns it into SIGINT
        status = "finishing…"
    }
    function toggle(mode) { active || asking !== "" ? stop() : start(mode) }

    // one line from the launcher: "", "region", "screen", "window", "stop", "gif"
    function command(line) {
        const parts = String(line || "").trim().split(/\s+/).filter(x => x !== "")
        const verb = (parts.shift() || (active || asking !== "" ? "stop" : "region")).toLowerCase()
        if (verb === "stop" || verb === "off") { stop(); return }
        if (verb === "gif") { gifCommand(parts.join(" ")); return }
        start(verb)
    }

    // "": the last recording · "<file> [start] [duration]"
    function gifCommand(line) {
        const parts = String(line || "").trim().split(/\s+/).filter(x => x !== "")
        let src = parts.length > 0 && parts[0].indexOf("/") >= 0 ? parts.shift() : ""
        if (src === "") src = last
        if (src === "") { notify("gif", "no recording yet — >rec region first, or give me a file"); return }
        if (src.startsWith("~/")) src = home + src.slice(1)
        const from = parts.length > 0 ? parts[0] : "0"
        const dur = parts.length > 1 ? parts[1] : "0"
        const out = src.replace(/\.[^.\/]+$/, "") + ".gif"
        if (gifProc.running) { notify("gif", "one is being made already"); return }
        gifProc.out = ""
        gifProc.command = ["sh", tool, "gif", src, out, from, dur, String(Config.gifWidth), String(Config.gifFps)]
        gifProc.running = true
        status = "making a gif…"
        notify("gif", "converting " + src.replace(home, "~"))
    }

    Timer {
        interval: 1000
        repeat: true
        running: root.active
        onTriggered: root.elapsed = Math.floor((Date.now() - root.startedAt) / 1000)
    }

    Process {
        id: proc
        stdout: SplitParser { onRead: line => root.status = line }
        stderr: SplitParser { onRead: line => root.status = line }
        onExited: code => {
            root.active = false
            root.pendingFile = root.file
            root.pendingExitCode = code
            root.file = ""
            if (root.pendingFile === "") {
                root.status = "recorder exited without an output path"
                return
            }
            verify.command = ["sh", "-c", "[ -s \"$1\" ] || exit 1; command -v ffprobe >/dev/null || exit 0; [ -n \"$(ffprobe -v error -select_streams v:0 -show_entries stream=width -of csv=p=0 \"$1\" 2>/dev/null)\" ]", "sh", root.pendingFile]          // a header with no picture is no recording
            verify.running = true
        }
    }
    Process {
        id: verify
        onExited: code => {
            const candidate = root.pendingFile
            const recorderCode = root.pendingExitCode
            root.pendingFile = ""
            if (code === 0) {
                root.last = candidate
                root.status = recorderCode === 0 ? "saved" : "saved after recorder exit " + recorderCode
                root.notify("recording saved", candidate.replace(root.home, "~") + "  ·  >gif turns it into a GIF")
            } else {
                root.status = recorderCode === 0 ? "no picture was recorded" : "recorder exited with " + recorderCode
                root.notify("recording failed", root.status, "dialog-error")
            }
        }
    }
    Process {
        id: gifProc
        property string out: ""
        stdout: SplitParser { onRead: line => { root.status = line; if (line.indexOf("/") === 0) gifProc.out = line } }
        stderr: SplitParser { onRead: line => root.status = line }
        onExited: code => {
            if (code === 0 && gifProc.out !== "")
                root.notify("gif ready", gifProc.out.replace(root.home, "~"), gifProc.out)
            else
                root.notify("gif failed", root.status)
        }
    }
    Process {
        id: backendProc
        running: true
        command: ["sh", Quickshell.shellPath("scripts/record.sh"), "backend"]
        stdout: StdioCollector { onStreamFinished: root.backend = text.trim() }
    }
}
