// PowerModes.qml — power profile switch (power-profiles-daemon / tuned-ppd through UPower).
// Loaded by Sidebar through a Loader: without the UPower module the rest of CONTROL still loads.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import Quickshell.Services.UPower
import qs.config
import qs.components

ColumnLayout {
    id: root
    spacing: 4
    property bool available: false
    property bool salon: false                 // WONDERLAND's CONTROL: the same pills as its other rows, in sentence case

    // is a profiles daemon on the system bus at all?
    Process {
        running: true
        command: ["sh", "-c", "command -v powerprofilesctl >/dev/null && powerprofilesctl get >/dev/null 2>&1"]
        onExited: code => root.available = code === 0
    }

    readonly property var modes: [
        { label: "SAVER", value: PowerProfile.PowerSaver, tip: "saver" },
        { label: "BALANCED", value: PowerProfile.Balanced, tip: "balanced" },
        { label: "PERFORMANCE", value: PowerProfile.Performance, tip: "performance" }
    ]

    RowLayout {
        Layout.fillWidth: true
        visible: root.salon
        spacing: 6
        Text {
            text: "Power"
            color: Theme.amber
            font.family: Theme.fontDisplay
            font.pixelSize: Theme.fontNormal
            font.bold: true
            Layout.rightMargin: 4
        }
        Repeater {
            model: root.modes
            Rectangle {
                id: pill
                required property var modelData
                readonly property bool usable: root.available && (modelData.value !== PowerProfile.Performance || PowerProfiles.hasPerformanceProfile)
                readonly property bool current: root.available && PowerProfiles.profile === modelData.value
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.px(28)
                radius: Theme.soft(height / 2)
                opacity: usable ? 1 : 0.45
                color: current ? Qt.alpha(Theme.accent, 0.24) : pillMouse.containsMouse && usable ? Theme.bgRaised : Theme.bgAlt
                border.width: 1
                border.color: current ? Theme.accent : Qt.alpha(Theme.amber, 0.3)
                Text {
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: pill.modelData.tip.charAt(0).toUpperCase() + pill.modelData.tip.slice(1)
                    color: pill.current ? Theme.fg : Theme.fgDim
                    font.family: Theme.fontDisplay
                    font.pixelSize: Theme.fontSmall
                    font.bold: pill.current
                }
                MouseArea {
                    id: pillMouse
                    anchors.fill: parent; hoverEnabled: true; enabled: pill.usable; cursorShape: Qt.PointingHandCursor
                    onClicked: PowerProfiles.profile = pill.modelData.value
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: !root.salon
        spacing: 6
        Txt { text: Theme.say("POWER"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.weight: Theme.tonal ? Font.DemiBold : Font.Bold; Layout.preferredWidth: 44 }
        Repeater {
            model: root.modes
            Btn {
                required property var modelData
                Layout.fillWidth: true
                label: modelData.label
                fontSize: Theme.tonal ? 11 : 10
                enabled: root.available && (modelData.value !== PowerProfile.Performance || PowerProfiles.hasPerformanceProfile)
                active: root.available && PowerProfiles.profile === modelData.value
                onClicked: PowerProfiles.profile = modelData.value
            }
        }
    }
    Txt {
        Layout.fillWidth: true
        visible: text !== ""
        text: !root.available ? "no power-profiles-daemon — pacman -S power-profiles-daemon"
            : PowerProfiles.degradationReason > 0 ? "performance degraded: "
              + (PerformanceDegradationReason.toString(PowerProfiles.degradationReason).toLowerCase())
            : ""
        color: Theme.fgFaint
        font.pixelSize: 10
        elide: Text.ElideRight
    }
}
