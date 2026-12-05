// Debug.qml — switch parts of the shell off at runtime to find what misbehaves:
//   qs -c revish ipc call debug off dock      (bar dock windows crt panels popups cava dbus sysmon)
//   qs -c revish ipc call debug on dock
//   qs -c revish ipc call debug list
// Not persistent: a reload turns everything back on.
pragma Singleton
import QtQuick
import Quickshell

Singleton {
    id: root
    readonly property var parts: ["bar", "dock", "windows", "crt", "panels", "popups", "cava", "dbus", "sysmon"]
    property var disabled: ({})
    function off(name) { return !!disabled[name] }
    function set(name, isOff) {
        const d = Object.assign({}, disabled)
        if (isOff) d[name] = true; else delete d[name]
        disabled = d
    }
    function list() { return parts.map(p => p + (disabled[p] ? " OFF" : " on")).join("\n") }
}
