// Quickshell can retain the old singleton list across a live reload.
// Keep this path resolvable for older generations without loading audio.
pragma Singleton
import QtQml

QtObject {
    readonly property string bankState: "none"
    readonly property string bankError: ""
    property var log: []
    function play(name) { return false }
    function toggle(on) {}
    function notification(app, summary) {}
}
