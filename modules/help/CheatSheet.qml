// CheatSheet.qml — every key this desktop answers to, on one screen.
// Opened with >keys, with a binding of your own (TUNER → SHORTCUTS → "shortcut sheet"),
// or over IPC. Esc or a click anywhere closes it.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]

    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: Ui.help && !Ui.authPending

    WlrLayershell.namespace: "zoria-help"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: visible ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    // [{ title, rows: [[keys, what]] }]
    readonly property var sections: {
        const out = []

        out.push({
            title: Compositor.nativeSession ? "GLOBAL  (the session's own keys — yours go in TUNER → SHORTCUTS)"
                                            : "GLOBAL  (KWin — rebind in System Settings → Shortcuts)",
            rows: Hotkeys.fixed.map(b => [b.key, b.label])
        })

        const mine = Shortcuts.binds.filter(b => b.key && b.action)
        out.push({
            title: mine.length > 0 ? "YOURS  (TUNER → SHORTCUTS)" : "YOURS  —  nothing bound yet (TUNER → SHORTCUTS)",
            rows: mine.map(b => [b.key, Shortcuts.actionLabel(b.action)])
        })

        out.push({
            title: "LAUNCHER",
            rows: [
                ["type", "apps, open windows, commands, files by name, arithmetic — Enter runs the top hit"],
                ["Tab", "on a folder: look only inside it; Backspace leaves (or type ~/Folder and words)"],
                ["drag", "a file or folder out of the list, into a window: the program gets it, the file stays where it is"],
                ["the microphone", "held or clicked: speak, the words come into the field and wait for your Enter"],
                [">", "command palette (>rec, >gif, >timer, >remind …)"],
                [";", "clipboard history · ;clear wipes it · Shift+Del removes one"],
                [":", "panels — :tapedeck :tuner :sonar :almanac :scribe …"],
                ["Tab", "complete the command name"],
                ["↑ ↓", "move · Enter accept · Esc close"],
                ["Ctrl+C", "kill the running background job"]
            ]
        })

        out.push({
            title: "PANELS  (floating windows)",
            rows: [
                ["drag the header", "move · double click maximises"],
                ["drag an edge", "resize"],
                ["Esc / Alt+F4", "close — the shell remembers size and state"],
                ["TAPEDECK", "Space play/pause · ←/→ seek 5 s · P/N track · +/− volume"]
            ]
        })

        const media = [
            ["media keys", "play/pause, next, previous — straight to the active player"],
            ["click the bar ticker", "the media popup"]
        ]
        out.push({ title: "MEDIA", rows: media })

        out.push({
            title: "SHELL",
            rows: [
                [">reload", "reload the shell after editing its files"],
                [">settings", "TUNER — every knob, applied live"],
                [">keys", "this sheet"],
                ["qs -p " + Quickshell.shellPath("") + " ipc call …", "everything from a terminal: panel, record, cinema, night, timer"]
            ]
        })
        return out
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.scrim
        MouseArea { anchors.fill: parent; onClicked: Ui.help = false }
    }

    Box {
        anchors.centerIn: parent
        width: Math.min(1100, parent.width - 80)
        height: Math.min(sheet.implicitHeight + 2 * Theme.pad + 40, parent.height - 80)
        brackets: true
        color: Theme.glassOverlay
        focus: true
        Keys.onEscapePressed: Ui.help = false
        Keys.onPressed: ev => { if (ev.key === Qt.Key_Question || ev.key === Qt.Key_F1) Ui.help = false }

        MouseArea { anchors.fill: parent }   // do not close when clicking the card itself

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.pad + 4
            spacing: Theme.gap

            RowLayout {
                Layout.fillWidth: true
                TypeText {
                    Layout.fillWidth: true
                    content: Theme.plain ? "Keyboard shortcuts" : "// KEYS"
                    font.family: Theme.fontDisplay
                    font.pixelSize: Theme.fontLarge
                }
                Txt {
                    text: Hotkeys.fixed.length + Shortcuts.binds.length + " bindings"
                    color: Theme.fgFaint
                    font.pixelSize: Theme.fontSmall
                }
                Btn { label: Theme.gClose; fontSize: 14; onClicked: Ui.help = false }
            }

            Flickable {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentHeight: sheet.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: sheet
                    width: parent.width
                    spacing: 14

                    Repeater {
                        model: root.sections

                        Column {
                            required property var modelData
                            width: sheet.width
                            spacing: 3

                            Txt {
                                text: modelData.title
                                color: Theme.fgDim
                                font.pixelSize: Theme.fontSmall
                                font.bold: true
                            }
                            Rectangle { width: parent.width; height: 1; color: Theme.lineDim }

                            Repeater {
                                model: modelData.rows
                                Row {
                                    required property var modelData
                                    width: sheet.width
                                    spacing: 12
                                    Txt {
                                        width: 220
                                        text: modelData[0]
                                        color: Theme.fg
                                        font.bold: true
                                        font.pixelSize: Theme.fontSmall
                                        elide: Text.ElideRight
                                    }
                                    Txt {
                                        width: parent.width - 232
                                        text: modelData[1]
                                        color: Theme.fgDim
                                        font.pixelSize: Theme.fontSmall
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        Crt { anchors.fill: parent; z: 50; running: root.visible }
    }
}
