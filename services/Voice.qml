// Voice.qml — speaking instead of typing (the user, 2026-12-23: "ta, koduj pasek na dole, zacznij od noxa"). The key held, it
// listens; let go, the words stand where you write: the launcher's field, or the window you were in. Pressed for a moment only,
// it goes on listening until the next press. Nothing is ever sent or run: no Enter is typed, and the launcher waits for yours.
// NOX's program does the listening (vendor/nox/src/voice.hpp, `zoria-nox --listen`): on this computer, never on the disk.
// Where passwords are written (the lock, a password prompt, a password manager, the settings, LOCKET) it does not listen at all.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import qs.config

Singleton {
    id: root
    property string phase: ""                  // "" | listening | writing | trouble
    readonly property bool on: phase === "listening" || phase === "writing"
    property bool latched: false               // listening with the key up: the strip takes the keyboard, for Esc and Enter
    property var levels: []                    // the last loudnesses, 0 to 1
    property int seconds: 0
    property string trouble: ""
    property bool forLauncher: false           // whom the words are for: the launcher, or
    property var target: null                  // this window
    property string into: ""                   // its name, for the strip
    property bool launcherDeaf: false          // the launcher is showing passwords (Launcher.qml)
    property string waiting: ""                // words for a launcher that is not open yet
    signal said(string words)                  // the launcher's
    property real since: 0

    function secret(w) {
        const app = String(w.appId || ""), title = String(w.title || "")
        return /locket|polkit|askpass|pinentry|kwallet|keepass|bitwarden|1password/i.test(app) || /quickshell|zoria/i.test(app) && /^settings\b/i.test(title)
    }
    function down() {                          // the key went down
        if (phase === "listening") { finish(); since = 0; return }
        if (on) return
        const w = ToplevelManager.activeToplevel
        forLauncher = Ui.launcher || !w
        if (ShellLock.locked || Ui.authPending || Ui.session || (Ui.launcher ? launcherDeaf : w && secret(w))) { fail("Not here: this is a place for passwords"); return }
        if (!Nox.engineThere) { fail("Speaking needs NOX, and it is not built"); return }
        target = forLauncher ? null : w
        const e = target ? DesktopEntries.byId(target.appId) || DesktopEntries.heuristicLookup(target.appId) : null
        into = forLauncher ? "the launcher" : e && e.name ? e.name : target.title || target.appId
        levels = []; seconds = 0; trouble = ""; latched = false
        since = Date.now()
        phase = "listening"
        ear.running = true
    }
    function up() {                            // and up
        if (phase !== "listening" || since === 0) return
        if (Date.now() - since > 350) finish(); else latched = true
    }
    function finish() { if (phase === "listening") { latched = false; ear.write("done\n") } }
    function drop() { latched = false; if (on) { phase = ""; ear.running = false } else if (phase === "trouble") phase = "" }
    function fail(why) { latched = false; trouble = why; phase = "trouble"; gone.restart() }

    function hear(o) {
        if (!on) return
        if (o.level !== undefined) { levels = levels.concat([o.level]).slice(-24); seconds = o.seconds || 0 }
        else if (o.writing) { latched = false; phase = "writing" }
        else if (o.error) fail(o.error)
        else if (o.text) give(o.text)
    }
    function give(words) {
        if (forLauncher) {
            phase = ""
            if (Ui.launcher && !launcherDeaf) said(words)
            else if (!Ui.launcher) { waiting = words; Ui.toggleLauncher() }
            return
        }
        // only into the window you spoke to: another one may be anything by now
        if (ToplevelManager.activeToplevel === target && !Ui.launcher && !secret(target)) { hand.words = words; hand.running = true; phase = "" }
        else keep(words, "You went elsewhere: the words are in the clipboard")
    }
    function keep(words, why) { copy.words = words; copy.running = true; fail(why) }

    Timer { id: gone; interval: 5000; onTriggered: if (root.phase === "trouble") root.phase = "" }
    Process {
        id: ear
        stdinEnabled: true
        command: [Nox.program, "--listen"]
        stdout: SplitParser { onRead: line => { let o = null; try { o = JSON.parse(line) } catch (e) { return } root.hear(o) } }
        onExited: if (root.on) root.fail("It stopped listening")
    }
    Process {                                  // the words go in on its standard input: a command line is seen by everybody
        id: hand
        property string words: ""
        stdinEnabled: true
        command: [Quickshell.shellPath("bin/zoria-helper"), "type"]
        onStarted: { write(words); stdinEnabled = false }
        onExited: code => { stdinEnabled = true; if (code !== 0) root.keep(words, code === 3 ? "No typing into windows here: the words are in the clipboard" : "Could not type: the words are in the clipboard"); words = "" }
    }
    Process {
        id: copy
        property string words: ""
        stdinEnabled: true
        command: ["wl-copy", "--type", "text/plain;charset=utf-8"]
        onStarted: { write(words); stdinEnabled = false }
        onExited: { stdinEnabled = true; words = "" }
    }
    Connections { target: ShellLock; function onLockedChanged() { if (ShellLock.locked) root.drop() } }
}
