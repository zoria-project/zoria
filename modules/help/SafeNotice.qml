// SafeNotice.qml — safe mode says what happened (ROADMAP 35; services/Settings.qml): the shell stopped right after
// starting, twice, so it came up on its defaults with your settings put aside. Two ways on: put them back and try again,
// or go on with the defaults (the files stay where they were put).
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Quickshell.screens[0]
    anchors { top: true }
    margins.top: 60
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: Settings.safeNotice
    implicitWidth: 620
    implicitHeight: box.implicitHeight + 2
    WlrLayershell.namespace: "revish-safe"
    WlrLayershell.layer: WlrLayer.Overlay

    Rectangle {
        id: box
        anchors.fill: parent
        implicitHeight: col.implicitHeight + 28
        color: Theme.bg
        border.width: 1
        border.color: Theme.critical
        radius: Math.min(Theme.radius, 10)
        ColumnLayout {
            id: col
            x: 16; y: 14
            width: parent.width - 32
            spacing: 8
            Txt { text: "Safe mode"; font.bold: true; font.pixelSize: Theme.fontLarge }
            Txt {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "The shell stopped right after starting, twice in a row, so this time it started with its built-in settings. "
                    + (Settings.safeAside !== "" ? "Yours were not deleted: they are in " + Settings.safeAside.replace(Quickshell.env("HOME") || "\u0000", "~") + "."
                                                 : "There were no saved settings to put aside, so they were not the cause.")
            }
            RowLayout {
                spacing: 8
                Btn { visible: Settings.safeAside !== ""; label: "PUT THEM BACK AND TRY AGAIN"; onClicked: Settings.safeRestore() }
                Btn { label: "GO ON WITH THE DEFAULTS"; active: true; onClicked: Settings.safeKeep() }
            }
        }
    }
}
