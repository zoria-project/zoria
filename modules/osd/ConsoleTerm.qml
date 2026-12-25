// ConsoleTerm.qml — the terminal of the drop-down console (Console.qml loads it, see there): your shell, in the preset's
// colours. It starts at the first visit; `exit` closes the console and the next visit starts anew.
import QtQuick
import Quickshell
import QMLTermWidget 2.0
import qs.config
import qs.services

QMLTermWidget {
    id: term
    font.family: Theme.terminalFont
    font.pointSize: Math.max(8, Theme.fontNormal * 0.78)
    blinkingCursor: true
    session: QMLTermSession {
        id: shellSession
        initialWorkingDirectory: String(Quickshell.env("HOME") || "/")
        shellProgram: AdminTerm.userShell
        onFinished: { term.started = false; Ui.dropConsole = false }
    }
    onWidthChanged: if (Ui.dropConsole) start()
    onHeightChanged: if (Ui.dropConsole) start()

    property bool started: false
    function start() {
        if (started || term.width < 40 || term.height < 40) return
        sync()
        shellSession.startShellProgram()
        started = true
        themePush.restart()
    }
    function focusTerm() { Qt.callLater(() => term.forceActiveFocus()) }
    function hex(c) {
        function byte(v) { return Math.round(Math.max(0, Math.min(1, v)) * 255).toString(16).padStart(2, "0") }
        return "#" + byte(c.r) + byte(c.g) + byte(c.b)
    }
    function sync() {
        const bg = TerminalTheme.bg
        term.colorScheme = (bg.r * 0.299 + bg.g * 0.587 + bg.b * 0.114) > 0.55 ? "BlackOnWhite" : "WhiteOnBlack"
        term.setBackgroundColor(TerminalTheme.bg)
        term.setForegroundColor(TerminalTheme.fg)
    }
    function pushAnsi() {                                   // the 16 colours of the shell inside, from the preset
        const pid = Number(shellSession.getShellPID())
        if (pid <= 0) { themePush.restart(); return }
        Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/terminal-theme.sh"), String(pid),
            hex(TerminalTheme.bg), hex(TerminalTheme.fg), hex(TerminalTheme.critical), hex(TerminalTheme.amber),
            hex(TerminalTheme.accent), hex(Theme.fgDim), hex(Theme.bgRaised), hex(Theme.line)])
    }
    Timer { id: themePush; interval: 220; onTriggered: term.pushAnsi() }
    Connections {
        target: TerminalTheme
        function onBgChanged() { term.sync(); themePush.restart() }
        function onFgChanged() { term.sync(); themePush.restart() }
        function onAccentChanged() { themePush.restart() }
    }
    Connections { target: Ui; function onDropConsoleChanged() { if (Ui.dropConsole) { term.start(); term.focusTerm() } } }
    Component.onCompleted: if (Ui.dropConsole) Qt.callLater(() => { term.start(); term.focusTerm() })
}
