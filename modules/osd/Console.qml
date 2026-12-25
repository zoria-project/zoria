// Console.qml — the drop-down console (Super+`, `ui:console`): a real terminal with your shell that slides down from the
// top of the screen and back up, like the console of the old first-person games, and keeps its session between visits
// (shell.qml keeps it once built). It wears the preset: its surface, the terminal palette (TerminalTheme), and the CRT
// lines where the preset has them. Esc belongs to the programs in it (an editor needs it); the same key that brought it
// closes it, or the × in its corner. The terminal itself is ConsoleTerm.qml, loaded and not declared: its module comes
// from the optional qmltermwidget package, and a missing import in a declared type stops the whole shell from loading.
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
    WlrLayershell.keyboardFocus: Ui.dropConsole && term.item ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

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
                        text: Theme.plain ? "Console" : "// CONSOLE"
                        color: Theme.fgDim
                        font.family: Theme.fontDisplay
                        font.pixelSize: Theme.fontSmall
                        font.weight: Font.DemiBold
                    }
                    Text {
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        text: term.item ? AdminTerm.userShellName + "  ·  Super+` hides it, the session stays" : "Super+` hides it"
                        color: Theme.fgFaint
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                        elide: Text.ElideRight
                    }
                    Btn { flat: true; label: Theme.gClose; fontSize: 13; Accessible.name: "Hide the console"; onClicked: Ui.dropConsole = false }
                }
                Loader {
                    id: term
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    focus: true
                    source: "ConsoleTerm.qml"
                    Txt {
                        visible: term.status === Loader.Error
                        anchors.centerIn: parent
                        text: "The console needs QMLTermWidget (Qt 6), the package qmltermwidget"
                        color: Theme.fg
                    }
                }
            }
            Crt { anchors.fill: parent; z: 50; running: root.visible }
        }
    }
}
