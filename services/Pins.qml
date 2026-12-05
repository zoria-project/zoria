// Pins.qml — the pinned applications of the dock, the task strip, the launcher's favourites and the F-key bar.
// One list for every workspace (Config.dockPins), or, with "only this workspace's windows" and "pinned per workspace"
// both on where the shell can tell a window's workspace, one list per workspace (Config.dockWorkspacePins, keyed by the
// workspace number). A workspace nothing was pinned on yet shows the shared list, so turning it on loses nothing.
pragma Singleton
import QtQuick
import Quickshell
import qs.config

Singleton {
    id: root

    readonly property bool perWorkspace: Config.dockPerDesktop && Config.dockPinsPerWorkspace && Windows.knowsWorkspaces
    readonly property string workspace: String(KWin.current)
    readonly property bool own: perWorkspace && Array.isArray(Config.dockWorkspacePins[workspace])
    // the pins of the workspace in front (or the shared ones)
    readonly property var current: own ? Config.dockWorkspacePins[workspace] : Config.dockPins

    function has(key) { return current.indexOf(key) >= 0 }
    function set(key, on) {
        const list = current.filter(k => k !== key)
        if (on) list.push(key)
        if (perWorkspace) {
            const map = Object.assign({}, Config.dockWorkspacePins)
            map[workspace] = list
            Settings.set(Settings.schema.find(i => i.key === "dockWorkspacePins"), map)
        } else {
            Settings.set(Settings.schema.find(i => i.key === "dockPins"), list)
        }
    }
    function toggle(key) { set(key, !has(key)) }
    // this workspace back to the shared list
    function shareAgain() {
        if (!own) return
        const map = Object.assign({}, Config.dockWorkspacePins)
        delete map[workspace]
        Settings.set(Settings.schema.find(i => i.key === "dockWorkspacePins"), map)
    }
}
