// BluetoothSettings.qml — the Bluetooth page: the radio, then every known or nearby device with what can be done with it.
// Scanning stops when the page is left.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 6

    onVisibleChanged: if (!visible && Bt.discovering) Bt.setDiscovering(false)

    SettingCard {
        width: parent.width
        SettingAction {
            title: "Bluetooth"
            note: !Bt.available ? "No Bluetooth adapter" : !Bt.enabled ? "The radio is off" : Bt.discovering ? "Looking for devices…" : "On"
            Btn { label: Bt.discovering ? "Stop scanning" : "Scan"; active: Bt.discovering; enabled: Bt.enabled; onClicked: Bt.setDiscovering(!Bt.discovering) }
            SettingSwitch { checked: Bt.enabled; enabled: Bt.available; onToggled: Bt.toggle() }
        }
    }

    Txt { visible: Bt.enabled; leftPadding: 2; topPadding: 6; text: "Devices"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    SettingCard {
        visible: Bt.enabled
        width: parent.width
        SettingAction {
            visible: Bt.devices.length === 0
            title: "No devices"
            note: "Press Scan to look for devices nearby"
        }
        Repeater {
            model: Bt.enabled ? Bt.devices : []
            SettingAction {
                id: device
                required property var modelData
                required property int index
                separator: index > 0
                title: modelData.name || modelData.address
                note: (modelData.connected ? "Connected" : modelData.paired ? "Paired" : "Available")
                    + (modelData.batteryAvailable ? "  ·  battery " + Math.round(modelData.battery * 100) + "%" : "")
                    + (modelData.pairing ? "  ·  pairing…" : "")
                noteColor: modelData.connected ? Theme.accentInk : Theme.fgDim
                Btn {
                    visible: device.modelData.paired
                    label: device.modelData.trusted ? "Trusted" : "Trust"
                    flat: true
                    active: device.modelData.trusted
                    onClicked: device.modelData.trusted = !device.modelData.trusted
                }
                Btn {
                    visible: device.modelData.paired
                    label: "Forget"
                    flat: true
                    danger: true
                    confirm: true
                    onClicked: device.modelData.forget()
                }
                Btn {
                    label: device.modelData.connected ? "Disconnect" : device.modelData.paired ? "Connect" : "Pair"
                    onClicked: Bt.activate(device.modelData)
                }
            }
        }
    }
}
