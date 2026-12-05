// BatteryPopup.qml — compact battery details and power-profile controls.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Services.UPower
import qs.config
import qs.services
import qs.components

BarPopup {
    id: root
    name: "battery"
    popupWidth: 390

    readonly property var device: UPower.displayDevice
    readonly property real rawPercentage: device && device.ready ? device.percentage : SysMon.batPct
    // Quickshell's UPower binding exposes 0..1, while SysMon exposes 0..100.
    readonly property real percentage: rawPercentage >= 0 && rawPercentage <= 1
        ? rawPercentage * 100 : rawPercentage
    readonly property real ratio: Math.max(0, Math.min(1, percentage / 100))
    readonly property string state: device && device.ready
        ? UPowerDeviceState.toString(device.state).replace(/([a-z])([A-Z])/g, "$1 $2").toLowerCase()
        : (SysMon.batStatus || "unknown").toLowerCase()
    readonly property real remaining: device && device.ready
        ? (device.timeToEmpty > 0 ? device.timeToEmpty : device.timeToFull)
        : 0
    readonly property bool charging: state.indexOf("charging") >= 0 && state.indexOf("discharging") < 0
    readonly property bool full: state.indexOf("fully charged") >= 0 || state === "full" || percentage >= 99.5
    readonly property bool low: !charging && !full && percentage <= 15
    readonly property string statusLine: full ? "FULLY CHARGED"
        : charging ? (remaining > 0 ? "CHARGING · FULL IN " + duration(remaining) : "CHARGING")
        : (remaining > 0 ? "ON BATTERY · " + duration(remaining) + " LEFT" : "ON BATTERY")

    title: "POWER // " + Math.round(percentage) + "% · " + state

    function duration(seconds) {
        if (!seconds || seconds <= 0) return ""
        const h = Math.floor(seconds / 3600)
        const m = Math.round((seconds % 3600) / 60)
        return (h > 0 ? h + "h " : "") + m + "m"
    }

    Rectangle {
        width: parent.width
        implicitHeight: batteryLayout.implicitHeight + 20
        color: Theme.bgAlt
        border.width: 1
        border.color: root.low ? Theme.critical : Theme.lineDim

        RowLayout {
            id: batteryLayout
            anchors.fill: parent
            anchors.margins: 10
            spacing: 12

            Txt {
                text: root.charging ? Theme.gBatteryCharging : Theme.gBattery
                font.pixelSize: 30
                color: root.low ? Theme.critical : Theme.fg
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 5
                RowLayout {
                    Layout.fillWidth: true
                    Txt { Layout.fillWidth: true; text: root.statusLine; color: root.low ? Theme.critical : Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                    Txt { text: Math.round(root.percentage) + "%"; font.pixelSize: Theme.fontLarge; font.bold: true }
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 8
                    color: Theme.bgRaised
                    border.width: 1
                    border.color: Theme.lineDim
                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.margins: 2
                        width: Math.max(0, (parent.width - 4) * root.ratio)
                        color: root.low ? Theme.critical : root.charging ? Theme.amber : Theme.accent
                    }
                }
            }
        }
    }

    GridLayout {
        width: parent.width
        columns: 2
        columnSpacing: 12
        rowSpacing: 4

        Txt { text: "DRAW"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; visible: root.device && root.device.ready && root.device.changeRate > 0 }
        Txt {
            Layout.fillWidth: true
            visible: root.device && root.device.ready && root.device.changeRate > 0
            text: visible ? root.device.changeRate.toFixed(1) + " W" : ""
            horizontalAlignment: Text.AlignRight
        }

        Txt { text: "HEALTH"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; visible: root.device && root.device.ready && root.device.healthSupported }
        Txt {
            Layout.fillWidth: true
            visible: root.device && root.device.ready && root.device.healthSupported
            text: visible ? Math.round(root.device.healthPercentage) + "%" : ""
            horizontalAlignment: Text.AlignRight
        }

        Txt { text: "MODEL"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; visible: root.device && root.device.ready && root.device.model !== "" }
        Txt {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            visible: root.device && root.device.ready && root.device.model !== ""
            text: visible ? root.device.model : ""
            horizontalAlignment: Text.AlignRight
            elide: Text.ElideRight
        }
    }

    Separator { vertical: false; width: parent.width }

    Loader {
        width: parent.width
        height: item ? item.implicitHeight : 0
        source: "../sidebar/PowerModes.qml"
    }

    Btn {
        width: parent.width
        label: "POWER SETTINGS"
        onClicked: {
            Settings.openDomain("POWER")
            Ui.popupClosed("battery")
        }
    }
}
