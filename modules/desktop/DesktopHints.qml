// DesktopHints.qml — one faint line on the empty desktop that says how to get around: the keys for the menu, the
// control panel, the window list and the key sheet, and that a right click opens a menu. It sits under the windows, so
// it is only seen while the desktop is bare. For presets whose bar says little; Config.desktopHints.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services

PanelWindow {
    id: root
    required property var modelData
    screen: modelData
    visible: Config.desktopHints
    anchors { bottom: true; left: true; right: true }
    // above a dock that is always there, and above a bar at the bottom
    margins.bottom: 26 + (Config.barPosition === "bottom" ? Config.barHeight : 0)
        + (Config.dockStyle !== "none" && Config.dockVisibility === "always" ? Config.dockIconSize + 44 : 0)
    implicitHeight: 24
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    mask: Region {}
    WlrLayershell.layer: WlrLayer.Bottom
    WlrLayershell.namespace: "revish-desktop"

    // the key bound to an action, from the same table the compositor's bindings are rendered from
    function keyFor(words, fallback) {
        const hit = Hotkeys.fixed.find(b => words.some(w => String(b.label).toLowerCase().indexOf(w) >= 0))
        return hit ? hit.key : fallback
    }
    readonly property string line: [
        keyFor(["launcher"], "Meta+Space") + "  menu",
        keyFor(["control"], "Meta+C") + "  control",
        keyFor(["switch windows (next)", "window list: next"], "Alt+Tab") + "  windows",
        keyFor(["key sheet"], "Meta+/") + "  all keys",
        Config.rootMenu !== "none" ? "right click  desktop menu" : ""
    ].filter(s => s !== "").join("     ·     ")

    Text {
        anchors.centerIn: parent
        text: root.line
        color: Qt.alpha(Theme.fgDim, 0.75)
        font.family: Theme.font
        font.pixelSize: Theme.fontSmall
    }
}
