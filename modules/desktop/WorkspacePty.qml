// Optional Qt 6 plugin. Loaded only when a desktop terminal is requested.
import QtQuick
import Quickshell
import QMLTermWidget 2.0
import qs.config
import qs.services

QMLTermWidget {
    id: terminal
    fillColor: "transparent"
    property bool clearBackground: false
    readonly property bool software: GraphicsInfo.api === GraphicsInfo.Software
    readonly property color keyColor: "#010203"
    onClearBackgroundChanged: if (started) syncColors()
    // The software scene graph cannot run a fragment shader.
    opacity: clearBackground && software ? 0.78 : 1
    layer.enabled: clearBackground && !software
    layer.effect: ShaderEffect {
        property var source
        property color background: terminal.keyColor
        fragmentShader: "terminal-alpha.frag.qsb"
    }
    property bool ended: false
    property bool started: false
    font.family: Theme.terminalFont
    font.pointSize: Math.max(9, Theme.fontSmall * 0.8)
    blinkingCursor: visible && activeFocus && !Config.reducedMotion
    focus: true
    session: QMLTermSession {
        id: pty
        initialWorkingDirectory: Quickshell.env("HOME") || "/"
        shellProgram: "/bin/sh"
        shellProgramArgs: ["-c", 'export PATH="$1:$PATH"; exec "$2"', "desktop-terminal",
                           Quickshell.shellPath("scripts/terminal-bin"), Quickshell.env("SHELL") || "/bin/sh"]
        onFinished: terminal.ended = true
    }
    function syncColors() {
        setBackgroundColor(clearBackground && !software ? keyColor : TerminalTheme.bg)
        setForegroundColor(TerminalTheme.fg)
    }
    Connections {
        target: TerminalTheme
        function onBgChanged() { terminal.syncColors() }
        function onFgChanged() { terminal.syncColors() }
    }
    function start() {
        if (started || width < 40 || height < 40) return
        started = true
        syncColors()
        pty.startShellProgram()
    }
    onWidthChanged: startup.restart()
    onHeightChanged: startup.restart()
    Timer { id: startup; interval: 0; running: true; onTriggered: terminal.start() }
    Shortcut { sequence: "Ctrl+Shift+C"; enabled: terminal.activeFocus; onActivated: terminal.copyClipboard() }
    Shortcut { sequence: "Ctrl+Shift+V"; enabled: terminal.activeFocus; onActivated: terminal.pasteClipboard() }
}
