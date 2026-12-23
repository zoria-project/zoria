// ShotPick.qml — what a screenshot is of, pointed at on the desktop itself (modules/shot/ShotPicker.qml): an area
// dragged, a window or a screen clicked. Whoever takes the picture (bin/zoria-helper labwc screenshot, for your keys and
// for an app that asked the system's portal) starts it over IPC with a token of its own and waits for the answer, a
// small file named after the token in $XDG_RUNTIME_DIR, the token again and:
//   "area X,Y WxH" · "window X,Y WxH" (the desktop's own coordinates) · "screen NAME" · "cancel"
// The answer is written once the picker is off the screen, so it is never in the picture. Nothing is taken here.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    property bool active: false
    property string mode: "area"                    // area | window | screen
    property string who: ""                         // the app that asked; "" for your own key
    property string token: ""
    property string pending: ""
    readonly property bool windows: Scan.placed     // the compositor says where windows are
    readonly property var modes: windows ? ["screen", "window", "area"] : ["screen", "area"]

    signal answered(string token, string what)      // for the shell's own askers (services/Rec.qml); others read the file

    // "ok PID": waiting for you; "busy": another one is open, or the screen is locked
    function begin(t, m, w) {
        if (!/^[a-z0-9]{8,64}$/.test(t)) return "bad"
        if (active || pending !== "" || ShellLock.locked) return "busy"
        token = t
        mode = modes.indexOf(m) >= 0 ? m : "area"
        who = String(w || "").trim().slice(0, 60)
        active = true
        return "ok " + Quickshell.processId
    }
    // the one who asked is gone
    function drop(t) { if (active && t === token) { active = false; token = "" } }
    function cancel() { if (active) answer("cancel") }
    function answer(what) {
        if (!active) return
        pending = what
        active = false
        gone.restart()
    }
    function cycle(d) { mode = modes[(modes.indexOf(mode) + d + modes.length) % modes.length] }

    Connections { target: ShellLock; function onLockedChanged() { if (ShellLock.locked) root.cancel() } }
    Timer {                                         // the layer is unmapped and the desktop has settled (at 120 ms its last frames still showed)
        id: gone
        interval: 250
        onTriggered: {
            out.path = (Quickshell.env("XDG_RUNTIME_DIR") || "/tmp") + "/zoria-shot-" + root.token
            out.setText(root.token + " " + root.pending + "\n")      // the token too: a text like the last one is not written again
            const token = root.token, what = root.pending
            root.pending = ""
            root.token = ""
            root.answered(token, what)
        }
    }
    FileView { id: out; preload: false; atomicWrites: true; printErrors: false }
}
