// HostedMirror.qml — a service whose live state stays in the shell while its panel runs as an application of its own
// (ROADMAP Open work 7.4; services/Panels.qml "hosted", app.qml). The shell holds the state and does the work (the
// downloads, the countdowns, RAVEN's engine, SONAR's readings), so nothing runs twice and the bar's chips keep their
// figures. While the application runs the shell writes `state` to <state dir>/hosted-<key>.json; the application reads
// it back (`received`) whenever it changes, and sends what is clicked to the shell (`forward`, IPC "hosted" in
// shell.qml, Panels.fromApp), the arguments URI-encoded as `qs ipc` splits an argument at a comma.
//
//   HostedMirror { id: mirror; key: "timer"; state: ({ timers: root.timers }); onReceived: s => root.timers = s.timers }
import QtQuick
import Quickshell
import Quickshell.Io

Scope {
    id: m
    required property string key
    property var state: ({})                       // what the shell has, as plain JSON (bound by the service)
    signal received(var s)

    readonly property bool inApp: Panels.hostKey !== ""             // any application: the live work is the shell's
    readonly property bool remote: Panels.hostKey === key           // this panel's application: it shows the shell's state
    readonly property bool serving: !inApp && Panels.hosted(key) && (!!Panels.open[key] || !!Panels.background[key])
    property bool applying: false                  // while received() runs: changes are the shell's, not clicks
    // the application has the shell's state: before that, a value set while the service is made is no click (and sent
    // on, it would undo what the shell did meanwhile)
    property bool synced: false
    property real quietUntil: 0
    function quiet() { return Date.now() < quietUntil }         // a value set here may meet an older one on its way
    readonly property string path: Settings.statePathOf("hosted-" + key + ".json")

    // the application: one of the service's actions, done by the shell; `hold` keeps a value set here for a moment
    function forward(fn, args, hold) {
        if (!inApp) return false
        if (hold) quietUntil = Date.now() + 1200
        Quickshell.execDetached(["qs", "-p", Quickshell.shellDir, "ipc", "call", "hosted", "invoke", key, fn,
                                 encodeURIComponent(JSON.stringify(args || []))])
        return true
    }

    onStateChanged: if (serving) writeLater.restart()
    onServingChanged: if (serving) writeLater.restart()
    Timer { id: writeLater; interval: 80; onTriggered: if (m.serving) file.setText(JSON.stringify(m.state) + "\n") }

    function take(text) {
        let s
        try { s = JSON.parse(text) } catch (e) { return }          // half written: the next change brings it whole
        if (!s || typeof s !== "object") return
        applying = true
        try { received(s) } finally { applying = false; synced = true }
    }
    FileView {
        id: file
        path: m.remote || m.serving ? m.path : ""
        printErrors: false
        watchChanges: m.remote
        onFileChanged: reload()
        onLoaded: if (m.remote) m.take(file.text())
    }
}
