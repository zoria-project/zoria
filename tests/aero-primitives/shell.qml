import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.components
import qs.config

// One test page for the AERO primitives (PRESETS 6.15 phase 1). Run: qs -p tests/aero-primitives
// Set REVISH_BLUR_PROBE_PATTERN=1 for a striped background layer so the blur is visible.
ShellRoot {
    PanelWindow {
        visible: Quickshell.env("REVISH_BLUR_PROBE_PATTERN") === "1"
        anchors { top: true; bottom: true; left: true; right: true }
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Background
        WlrLayershell.namespace: "revish-aero-pattern"
        color: "#eeeeee"
        mask: Region {}
        Repeater {
            model: 80
            Rectangle { required property int index; x: index * 16; width: 8; height: parent.height; color: "#223344" }
        }
    }
    PanelWindow {
        id: page
        implicitWidth: 620
        implicitHeight: 260
        anchors.bottom: true
        margins.bottom: 40
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.namespace: "revish-aero-primitives"
        color: "transparent"
        BackgroundEffect.blurRegion: bar.blurRegion

        GlassSurface {
            id: bar
            x: 10; y: 150; width: parent.width - 20; height: 44
            Row {
                anchors.fill: parent; anchors.leftMargin: 70; spacing: 2
                Repeater {
                    model: [["#e8453c", true, false], ["#f5b800", true, true], ["#2ec46b", false, false], ["#1769c9", false, false]]
                    GlowIcon {
                        required property var modelData
                        glow: modelData[0]; running: modelData[1]; focused: modelData[2]
                        height: 40
                        icon: Rectangle { anchors.fill: parent; radius: 8; color: modelData[0] }
                    }
                }
            }
        }
        Orb { x: 12; y: 150 + 44 - 54 + 7 }
        Row {
            x: 14; y: 20; spacing: 6
            GlossButton { text: "OK" }
            GlossButton { text: "Cancel" }
            GlossButton { text: "✕"; danger: true; implicitWidth: 46 }
        }
        Balloon { x: page.width - 270; y: 10; width: 260; title: "Download finished"; body: "Two files were saved to Downloads." }
    }
}
