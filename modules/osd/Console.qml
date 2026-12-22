// Console.qml — the drop-down console (Super+`, `ui:console`): a real terminal with your shell that slides down from the
// top of the screen and back up, like the console of the old first-person games, and keeps its session between visits
// (shell.qml keeps it once built). It wears the preset: its surface, the terminal palette (TerminalTheme), and the CRT
// lines where the preset has them. Esc belongs to the programs in it (an editor needs it); the same key that brought it
// closes it, or the × in its corner.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import QMLTermWidget 2.0
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]
    anchors { top: true; left: true; right: true }
    readonly property bool barOnTop: Config.barPosition === "top"
    margins.top: barOnTop ? Config.barHeight + 2 * Config.barInset + Theme.shadow : Config.barInset
    margins.left: Config.barInset
    margins.right: Config.barInset
    exclusionMode: ExclusionMode.Ignore
    implicitHeight: Math.round((screen ? screen.height : 1080) * 0.42)
    color: "transparent"
    visible: rev.shown
    WlrLayershell.namespace: "zoria-console"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: Ui.dropConsole ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    property bool started: false
    function start() {
        if (started || term.width < 40 || term.height < 40) return
        sync()
        session.startShellProgram()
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
        const pid = Number(session.getShellPID())
        if (pid <= 0) { themePush.restart(); return }
        Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/terminal-theme.sh"), String(pid),
            hex(TerminalTheme.bg), hex(TerminalTheme.fg), hex(TerminalTheme.critical), hex(TerminalTheme.amber),
            hex(TerminalTheme.accent), hex(Theme.fgDim), hex(Theme.bgRaised), hex(Theme.line)])
    }
    Timer { id: themePush; interval: 220; onTriggered: root.pushAnsi() }
    Connections {
        target: TerminalTheme
        function onBgChanged() { root.sync(); themePush.restart() }
        function onFgChanged() { root.sync(); themePush.restart() }
        function onAccentChanged() { themePush.restart() }
    }
    Connections { target: Ui; function onDropConsoleChanged() { if (Ui.dropConsole) { root.start(); root.focusTerm() } } }
    Component.onCompleted: if (Ui.dropConsole) Qt.callLater(() => { root.start(); root.focusTerm() })

    // it drops from the top edge and goes back up the same way (components/Reveal.qml)
    Reveal { id: rev; anchors.fill: parent; open: Ui.dropConsole; edge: "top"; distance: 48
        Box {
            anchors.fill: parent
            ceremonial: true
            brackets: !Theme.tonal
            color: TerminalTheme.bg
            border.color: Theme.tonal ? Theme.alpha(Theme.fg, 0.08) : Theme.line

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.tonal ? 10 : 6
                spacing: 4
                RowLayout {                                    // a thin title strip: what it is and how it goes away
                    Layout.fillWidth: true
                    spacing: 8
                    Text { text: Theme.gTerminal; color: Theme.fgDim; font.family: Theme.font; font.pixelSize: 13 }
                    Text {
                        text: Theme.tonal ? "Console" : "// CONSOLE"
                        color: Theme.fgDim
                        font.family: Theme.fontDisplay
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.DemiBold
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: AdminTerm.userShellName + "  ·  Super+` hides it, the session stays"
                        color: Theme.fgFaint
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                        elide: Text.ElideRight
                    }
                    Btn { flat: true; label: Theme.gClose; fontSize: 13; Accessible.name: "Hide the console"; onClicked: Ui.dropConsole = false }
                }
                QMLTermWidget {
                    id: term
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    font.family: Theme.terminalFont
                    font.pointSize: Math.max(8, Theme.fontNormal * 0.78)
                    blinkingCursor: true
                    session: QMLTermSession {
                        id: session
                        initialWorkingDirectory: String(Quickshell.env("HOME") || "/")
                        shellProgram: AdminTerm.userShell
                        onFinished: { root.started = false; Ui.dropConsole = false }       // `exit` closes it; the next visit starts anew
                    }
                    onWidthChanged: if (Ui.dropConsole) root.start()
                    onHeightChanged: if (Ui.dropConsole) root.start()
                }
            }
            Crt { anchors.fill: parent; z: 50; running: root.visible }
        }
    }
}
