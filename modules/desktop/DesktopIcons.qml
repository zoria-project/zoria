// DesktopIcons.qml — icons on the desktop layer (PRESETS 0.8 "desktop icons"): volumes, home, trash, as a column at one
// edge. Used by the retro presets (Workbench disk icons first). Click selects (inverted), double-click opens. Only
// the icons take input; the rest of the desktop stays click-through so the compositor's own root menu still works.
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    required property var modelData
    screen: modelData
    anchors { top: true; bottom: true; left: Config.desktopIconSide === "left"; right: Config.desktopIconSide === "right" }
    margins { top: Config.barHeight + 2 * Config.barMargin + 12; bottom: 24; left: 14; right: 14 }
    implicitWidth: Config.desktopIconSize + 52
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    // the look's own icons (volumes, home, trash) when it has them on; your shortcuts always, whatever the look
    readonly property bool own: (Config.desktopShortcuts || []).length > 0
    visible: Config.desktopIconsOn || own
    mask: Region { item: column }
    WlrLayershell.layer: WlrLayer.Bottom
    WlrLayershell.namespace: "revish-desktop"

    property var volumes: []
    property int selected: -1

    Process {
        id: lsblk
        running: Config.desktopIconsOn && Config.desktopIconItems.indexOf("volumes") >= 0
        command: ["lsblk", "-J", "-o", "NAME,LABEL,MOUNTPOINTS,TYPE,RM"]
        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    // util-linux >= 2.37 reports every mount of a device in `mountpoints` (btrfs subvolumes mount several times)
                    const out = [], seen = {}, walk = n => {
                        const mp = (n.mountpoints || [n.mountpoint]).filter(m => m && m !== "[SWAP]"
                            && !/^\/(boot|efi|var|usr|etc|run\/(?!media)|sys|proc|dev)/.test(m))
                        const m = mp.indexOf("/") >= 0 ? "/" : mp[0]
                        if (m && !seen[m]) {
                            seen[m] = true
                            out.push({ name: n.label || (m === "/" ? "System" : m.split("/").pop()), path: m,
                                       icon: n.rm ? "drive-removable-media" : "drive-harddisk" })
                        }
                        for (const c of (n.children || [])) walk(c)
                    }
                    for (const d of JSON.parse(text).blockdevices) walk(d)
                    root.volumes = out
                } catch (e) {}
            }
        }
    }
    Timer { interval: 15000; running: root.visible; repeat: true; onTriggered: lsblk.running = true }

    readonly property var entries: {
        const out = []
        for (const k of (Config.desktopIconsOn ? Config.desktopIconItems : [])) {
            if (k === "volumes") for (const v of volumes) out.push(v)
            else if (k === "home") out.push({ name: "Home", path: Quickshell.env("HOME") || "/", icon: "user-home" })
            else if (k === "trash") out.push({ name: "Trash", path: "trash:///", icon: "user-trash" })
        }
        // the applications you put here (ROADMAP 70): tied to the application, not to a look
        DesktopEntries.applications.values
        for (const id of (Config.desktopShortcuts || [])) {
            const e = DesktopEntries.byId(id) || DesktopEntries.byId(String(id).replace(/\.desktop$/, ""))
            if (e) out.push({ name: e.name, path: "", icon: e.icon, app: e, appId: String(id) })
        }
        return out
    }

    Column {
        id: column
        spacing: 14
        anchors.top: parent.top
        anchors.right: Config.desktopIconSide === "right" ? parent.right : undefined
        anchors.left: Config.desktopIconSide === "left" ? parent.left : undefined
        Repeater {
            model: root.entries
            Item {
                id: tile
                required property var modelData
                required property int index
                readonly property bool sel: root.selected === index
                width: Config.desktopIconSize + 40; height: Config.desktopIconSize + 34
                Rectangle {                                      // selected: the image inverts
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Config.desktopIconSize + 8; height: Config.desktopIconSize + 8
                    color: tile.sel ? Theme.accent : "transparent"
                    border.width: tile.sel ? 1 : 0; border.color: Theme.line
                }
                AppIcon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 4
                    width: Config.desktopIconSize; height: width
                    source: Icons.resolve(tile.modelData.icon, tile.modelData.appId || "")
                    fallbackText: tile.modelData.name
                    ink: tile.sel ? Theme.onAccent : Theme.fg
                }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom
                    width: cap.implicitWidth + 8; height: cap.implicitHeight + 2
                    color: tile.sel ? Theme.accent : Theme.bgAlt
                    border.width: 1; border.color: Theme.lineDim
                    Text {
                        id: cap
                        anchors.centerIn: parent
                        text: tile.modelData.name
                        color: tile.sel ? Theme.onAccent : Theme.fg
                        font.family: Theme.font; font.pixelSize: Theme.fontSmall
                        elide: Text.ElideRight; width: Math.min(implicitWidth, tile.width - 8)
                    }
                }
                MouseArea {
                    id: tileMouse
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: ev => {
                        root.selected = tile.index
                        if (ev.button !== Qt.RightButton) return
                        // the window hugs one side of the screen: the menu wants screen coordinates
                        const at = tileMouse.mapToItem(null, ev.x, ev.y)
                        const sx = Config.desktopIconSide === "right" ? at.x + root.screen.width - root.width : at.x
                        if (tile.modelData.app) {
                            const id = tile.modelData.appId, e = tile.modelData.app
                            const list = [{ label: "Open", run: () => e.execute() }, { label: "Change Icon…", run: () => Icons.pickOwn(id) }]
                            if (Icons.hasOwn(id)) list.push({ label: "Restore Default Icon", run: () => Icons.setOwn(id, "") })
                            list.push(null)
                            list.push({ label: "Remove Desktop Shortcut", run: () => Icons.setOnDesk(id, false) })
                            Menus.open(list, sx, at.y, root.screen)
                            return
                        }
                        const path = tile.modelData.path
                        Menus.open([{ label: "Open", run: () => Icons.openFolder(path) }]
                                   .concat(path.startsWith("/") && Nox.offered("files") ? [{ label: "Send to NOX", run: () => Nox.attachPath(path, true) }] : []),
                                   sx, at.y, root.screen)
                    }
                    onDoubleClicked: { if (tile.modelData.app) tile.modelData.app.execute(); else Icons.openFolder(tile.modelData.path) }
                }
            }
        }
    }
}
