import QtQuick
import Quickshell
import Quickshell.Wayland

// Run independently from the desktop shell on Hyprland or Wayfire.
// Both halves have the same tint; only the left half requests compositor blur.
ShellRoot {
    PanelWindow {
        id: pattern
        visible: Quickshell.env("ZORIA_BLUR_PROBE_PATTERN") === "1"
        anchors { top: true; bottom: true; left: true; right: true }
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Background
        WlrLayershell.namespace: "zoria-blur-pattern"
        color: "#eeeeee"
        mask: Region {}
        Repeater {
            model: Math.ceil(pattern.width / 12)
            Rectangle {
                required property int index
                x: index * 12
                width: 12
                height: pattern.height
                color: index % 2 === 0 ? "#eeeeee" : "#111111"
            }
        }
    }

    PanelWindow {
        id: probe
        implicitWidth: 640
        implicitHeight: 180
        anchors.bottom: true
        margins.bottom: 48
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Top
        WlrLayershell.namespace: "zoria-blur-probe"
        color: "transparent"

        BackgroundEffect.blurRegion: Region {
            width: probe.width / 2
            height: probe.height
        }

        Row {
            anchors.fill: parent
            Repeater {
                model: ["Blur requested", "Same tint, no blur request"]
                Rectangle {
                    required property string modelData
                    width: probe.width / 2
                    height: probe.height
                    color: "#994f8fd6"
                    border.width: 1
                    border.color: "#cceeff"
                    Text {
                        anchors.centerIn: parent
                        width: parent.width - 24
                        textFormat: Text.PlainText
                        text: modelData
                        color: "white"
                        font.pixelSize: 17
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
    }
}
