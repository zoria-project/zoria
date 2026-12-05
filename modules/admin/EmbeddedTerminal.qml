// EmbeddedTerminal.qml — two real PTY-backed terminal emulators rendered as
// QML items. They inherit the live shell Theme instead of using an external
// Alacritty window or tmux.
import QtQuick
import Quickshell
import Quickshell.Io
import QMLTermWidget 2.0
import qs.config
import qs.services

Rectangle {
    id: root
    color: TerminalTheme.bg
    border.width: 1
    border.color: Theme.lineDim
    radius: Theme.radius
    clip: true

    property int token: 0
    property bool logStarted: false
    property bool userStarted: false
    function startReady() {
        if (width < 40 || height < 40 || !Ui.admin) return
        if (!logStarted) { syncOne(logTerm); logSession.startShellProgram(); logStarted = true }
        if (!userStarted) { syncOne(userTerm); userSession.startShellProgram(); userStarted = true }
        themePush.restart()
    }
    onWidthChanged: startup.restart()
    onHeightChanged: startup.restart()
    Timer { id: startup; interval: 0; onTriggered: root.startReady() }
    Connections {
        target: Ui
        function onAdminChanged() { if (Ui.admin) startup.restart() }
    }
    property var pending: []
    readonly property bool terminalFocused: logTerm.activeFocus || userTerm.activeFocus
    readonly property string logJobPath: Quickshell.statePath("admin-log-job")
    readonly property string userJobPath: Quickshell.statePath("admin-user-job")

    FileView { id: logJobFile; path: root.logJobPath; printErrors: false }
    FileView { id: userJobFile; path: root.userJobPath; printErrors: false }

    function term(name) { return name === "log" ? logTerm : userTerm }
    function sess(name) { return name === "log" ? logSession : userSession }
    function focusCurrent() { Qt.callLater(() => term(AdminTerm.session).forceActiveFocus()) }
    function jobFile(name) { return name === "log" ? logJobFile : userJobFile }
    function jobPath(name) { return name === "log" ? logJobPath : userJobPath }
    function shellArgs(name) {
        if (AdminTerm.userShellName !== "fish") return []
        const file = AdminTerm.q(jobPath(name))
        const hook = "function __revish_job_done --on-event fish_postexec; set -l f " + file
            + "; if test -s $f; set -l n (string trim < $f); command rm -f $f; printf '\\nJOB #%s done\\n' $n; end; end"
        return ["--init-command", hook]
    }
    function send(name, command) {
        startReady()
        sess(name).sendText(String(command) + "\n")
        if (AdminTerm.session === name) focusCurrent()
    }
    function run(name, command, done) {
        startReady()
        const job = ++token
        const marker = "JOB #" + job + " done"
        if (done) pending = pending.concat([{ name: name, marker: marker, callback: done, since: Date.now() }])
        if (AdminTerm.userShellName === "fish") {
            // fish_postexec prints the completion line after the clean command.
            // Nothing technical is appended to the command visible in the PTY.
            jobFile(name).setText(String(job) + "\n")
            sess(name).sendText(String(command) + "\n")
        } else {
            // Portable fallback for shells without an event hook.
            sess(name).sendText(String(command) + "; printf '\\n" + marker + "\\n'\n")
        }
        if (done && !donePoll.running) donePoll.start()
        if (AdminTerm.session === name) focusCurrent()
    }
    function interrupt(name) { sess(name).sendText("\x03") }
    function clear(name) { sess(name).sendText("\x0c") }
    function handleNavigationKey(ev) {
        if (ev.key === Qt.Key_Escape) {
            Ui.admin = false
            ev.accepted = true
            return
        }
        if (ev.key === Qt.Key_P && (ev.modifiers & Qt.AltModifier)) {
            AdminTerm.focusPanel()
            ev.accepted = true
        }
    }

    function hex(c) {
        function byte(v) { return Math.round(Math.max(0, Math.min(1, v)) * 255).toString(16).padStart(2, "0") }
        return "#" + byte(c.r) + byte(c.g) + byte(c.b)
    }
    function pushAnsi() {
        if (!logStarted || !userStarted) return
        const lp = Number(logSession.getShellPID())
        const up = Number(userSession.getShellPID())
        if (lp <= 0 || up <= 0) { themePush.restart(); return }
        const colors = [hex(TerminalTheme.bg), hex(TerminalTheme.fg), hex(TerminalTheme.critical), hex(TerminalTheme.amber),
            hex(TerminalTheme.accent), hex(Theme.fgDim), hex(Theme.bgRaised), hex(Theme.line)]
        const script = Quickshell.shellPath("scripts/terminal-theme.sh")
        Quickshell.execDetached(["sh", script, String(lp)].concat(colors))
        Quickshell.execDetached(["sh", script, String(up)].concat(colors))
    }

    function syncOne(t) {
        const bg = root.color
        const light = (bg.r * 0.299 + bg.g * 0.587 + bg.b * 0.114) > 0.55
        t.colorScheme = light ? "BlackOnWhite" : "WhiteOnBlack"
        // These slots update the live terminal palette, including already
        // rendered cells, whenever a shell theme or wallpaper palette changes.
        t.setBackgroundColor(TerminalTheme.bg)
        t.setForegroundColor(TerminalTheme.fg)
    }
    function syncTheme() {
        syncOne(logTerm)
        syncOne(userTerm)
        themePush.restart()
    }

    Timer { id: themePush; interval: 180; onTriggered: root.pushAnsi() }

    Connections {
        target: TerminalTheme
        function onBgChanged() { root.syncTheme() }
        function onFgChanged() { root.syncTheme() }
        function onAccentChanged() { themePush.restart() }
        function onCriticalChanged() { themePush.restart() }
        function onAmberChanged() { themePush.restart() }

    }

    Timer {
        id: donePoll
        interval: 180
        repeat: true
        onTriggered: {
            const left = []
            for (const p of root.pending) {
                const history = String(root.sess(p.name).history || "")
                if (history.indexOf(p.marker) >= 0) p.callback()
                else if (Date.now() - p.since < 30 * 60 * 1000) left.push(p)
            }
            root.pending = left
            if (left.length === 0) stop()
        }
    }

    QMLTermWidget {
        id: logTerm
        anchors.fill: parent
        anchors.margins: 6
        visible: AdminTerm.session === "log"
        font.family: Theme.terminalFont
        font.pointSize: Math.max(8, Theme.fontSmall * 0.75)
        blinkingCursor: true
        session: QMLTermSession {
            id: logSession
            initialWorkingDirectory: String(Quickshell.env("HOME") || "/")
            shellProgram: AdminTerm.userShell
            shellProgramArgs: root.shellArgs("log")
        }
        Keys.priority: Keys.BeforeItem
        Keys.onPressed: ev => root.handleNavigationKey(ev)
        Component.onCompleted: {
            root.syncOne(logTerm)
            startup.restart()
        }
    }

    QMLTermWidget {
        id: userTerm
        anchors.fill: parent
        anchors.margins: 6
        visible: AdminTerm.session === "user"
        font.family: Theme.terminalFont
        font.pointSize: Math.max(8, Theme.fontSmall * 0.75)
        blinkingCursor: true
        session: QMLTermSession {
            id: userSession
            initialWorkingDirectory: String(Quickshell.env("HOME") || "/")
            shellProgram: AdminTerm.userShell
            shellProgramArgs: root.shellArgs("user")
        }
        Keys.priority: Keys.BeforeItem
        Keys.onPressed: ev => root.handleNavigationKey(ev)
        Component.onCompleted: {
            root.syncOne(userTerm)
            startup.restart()
        }
    }

    Shortcut { sequence: "Ctrl+Shift+C"; onActivated: root.term(AdminTerm.session).copyClipboard() }
    Shortcut { sequence: "Ctrl+Shift+V"; onActivated: root.term(AdminTerm.session).pasteClipboard() }

    Component.onCompleted: AdminTerm.registerBridge(root)
    Component.onDestruction: AdminTerm.unregisterBridge(root)
}
