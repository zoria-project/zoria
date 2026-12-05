// Bt.qml — Bluetooth through the native Quickshell.Bluetooth (BlueZ) module.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Bluetooth

Singleton {
    id: root
    readonly property var adapter: Bluetooth.defaultAdapter
    readonly property bool available: !!adapter
    readonly property bool enabled: available && adapter.enabled
    readonly property bool discovering: available && adapter.discovering

    readonly property var devices: {
        if (!available) return []
        const list = (adapter.devices.values || []).slice()
        const rank = d => d.connected ? 0 : (d.paired ? 1 : 2)
        return list.sort((a, b) => rank(a) - rank(b) || String(a.name).localeCompare(String(b.name)))
    }
    readonly property var connected: devices.filter(d => d.connected)

    function setEnabled(on) { if (available) adapter.enabled = on }
    function toggle() { setEnabled(!enabled) }
    function setDiscovering(on) { if (available && enabled) adapter.discovering = on }

    function activate(d) {
        if (d.connected) d.disconnect()
        else if (d.paired) d.connect()
        else { d.trusted = true; d.pair() }
    }

    // stop scanning after a while, it drains battery
    Timer { interval: 30000; running: root.discovering; onTriggered: root.setDiscovering(false) }
}
