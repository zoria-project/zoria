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

    // is a profiles daemon on the system bus at all?
    Process {
        running: true
        command: ["sh", "-c", "command -v powerprofilesctl >/dev/null && powerprofilesctl get >/dev/null 2>&1"]
        onExited: code => root.available = code === 0
    }

    readonly property var modes: [
        { label: "SAVER", value: PowerProfile.PowerSaver, tip: "power saver" },
        { label: "BALANCED", value: PowerProfile.Balanced, tip: "balanced" },
        { label: "PERFORMANCE", value: PowerProfile.Performance, tip: "performance" }
    ]

    RowLayout {
        Layout.fillWidth: true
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
