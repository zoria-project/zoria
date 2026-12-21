// NetworkSettings.qml — the Network page: the Wi-Fi radio and its networks, then the wired connections, each a row with
// its state on the left and what can be done with it on the right. A network that needs a password asks for it in place.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 6
    onVisibleChanged: if (visible) Net.prepare()

    property string passwordFor: ""

    Txt {
        visible: Net.error !== ""
        width: parent.width
        text: Net.error
        color: Theme.critical
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
    }

    Txt { leftPadding: 2; text: "Wi-Fi"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    SettingCard {
        width: parent.width
        SettingAction {
            title: "Wi-Fi"
            note: !Net.wifiEnabled ? "The radio is off" : Net.scanning ? "Looking for networks…"
                : Net.scannedOnce && Net.networks.length === 0 ? "No networks found" : Net.networks.length + " networks in range"
            Btn { label: Net.scanning ? "Scanning…" : "Rescan"; enabled: Net.wifiEnabled && !Net.scanning; onClicked: Net.scan() }
            SettingSwitch { checked: Net.wifiEnabled; onToggled: Net.setWifi(!Net.wifiEnabled) }
        }
        Repeater {
            model: Net.wifiEnabled ? Net.networks : []
            Column {
                id: netItem
                required property var modelData
                width: parent.width
                SettingAction {
                    separator: true
                    title: netItem.modelData.ssid
                    note: (netItem.modelData.active ? "Connected" : "Available") + "  ·  " + netItem.modelData.signal + "%  ·  "
                        + (netItem.modelData.secure ? "secured" : "open")
                    noteColor: netItem.modelData.active ? Theme.accentInk : Theme.fgDim
                    Btn {
                        label: Net.busySsid === netItem.modelData.ssid ? "Connecting…" : netItem.modelData.active ? "Disconnect" : "Connect"
                        onClicked: {
                            if (netItem.modelData.active) Net.disconnectDevice(Net.wifiDevice)
                            else Net.connect(netItem.modelData.ssid, "")
                        }
                    }
                }
                // password prompt
                RowLayout {
                    x: 14
                    width: parent.width - 28
                    visible: Net.needsPassword === netItem.modelData.ssid || root.passwordFor === netItem.modelData.ssid
                    spacing: 6
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        radius: Math.min(Theme.radius, 4)
                        color: Theme.bg
                        border.width: 1
                        border.color: pw.activeFocus ? Theme.accent : Theme.lineDim
                        TextInput {
                            id: pw
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            verticalAlignment: TextInput.AlignVCenter
                            echoMode: TextInput.Password
                            color: Theme.fg
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSmall
                            onVisibleChanged: if (visible) forceActiveFocus()
                            Keys.onReturnPressed: { Net.connect(netItem.modelData.ssid, text); text = "" }
                            Txt { visible: parent.text === ""; text: "Password for " + netItem.modelData.ssid; color: Theme.fgFaint; height: parent.height; font.pixelSize: Theme.fontSmall }
                        }
                    }
                    Btn { label: "Join"; onClicked: { Net.connect(netItem.modelData.ssid, pw.text); pw.text = "" } }
                }
                Item { width: 1; height: Net.needsPassword === netItem.modelData.ssid || root.passwordFor === netItem.modelData.ssid ? 10 : 0 }
            }
        }
    }

    Txt { visible: Net.ethernet.length > 0; leftPadding: 2; topPadding: 6; text: "Wired"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    SettingCard {
        visible: Net.ethernet.length > 0
        width: parent.width
        Repeater {
            model: Net.ethernet
            SettingAction {
                required property var modelData
                required property int index
                separator: index > 0
                title: modelData.device
                note: (modelData.state === "connected" ? "Connected" : "Disconnected")
                    + (modelData.connection && modelData.connection !== "--" ? "  ·  " + modelData.connection : "")
                noteColor: modelData.state === "connected" ? Theme.accentInk : Theme.fgDim
                Btn {
                    label: modelData.state === "connected" ? "Disconnect" : "Connect"
                    onClicked: modelData.state === "connected" ? Net.disconnectDevice(modelData.device) : Net.connectDevice(modelData.device)
                }
            }
        }
    }
}
