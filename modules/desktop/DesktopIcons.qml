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
    readonly property int barRoom: Config.barHeight + 2 * Config.barMargin
    margins {
        top: Config.barPosition === "top" ? root.barRoom + 12 : 24
        bottom: Config.barPosition === "bottom" ? root.barRoom + 12 : 24
        left: Config.barPosition === "left" ? root.barRoom + 14 : 14
        right: Config.barPosition === "right" ? root.barRoom + 14 : 14
    }
    implicitWidth: Config.desktopIconSize + 52
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    // the look's own icons (volumes, home, trash) when it has them on; your shortcuts always, whatever the look
    readonly property bool own: (Config.desktopShortcuts || []).length > 0 || Config.desktopFiles.length > 0
    visible: Config.desktopIconsOn || own
    mask: Region { item: column }
    WlrLayershell.layer: WlrLayer.Bottom
    WlrLayershell.namespace: "zoria-desktop"

    property var volumes: []
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.OnDemand
    readonly property bool watchVolumes: Config.desktopIconsOn && Config.desktopIconItems.indexOf("volumes") >= 0

    Process {
        id: lsblk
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
                    if (JSON.stringify(root.volumes) !== JSON.stringify(out)) root.volumes = out
                } catch (e) {}
            }
        }
    }
    Timer {
        interval: 15000
        running: root.visible && root.watchVolumes
        repeat: true
        triggeredOnStart: true
        onTriggered: if (!lsblk.running) lsblk.running = true
    }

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
        for (const path of Config.desktopFiles) {
            if (typeof path !== "string" || !path.startsWith("/")) continue
            const name = path.split("/").filter(Boolean).pop() || "/"
            out.push({ name, path, shortcut: true, icon: path.endsWith("/") ? "folder"
                : /\.(png|jpe?g|gif|webp|svg|avif)$/i.test(name) ? "image-x-generic"
                : /\.pdf$/i.test(name) ? "application-pdf" : "text-x-generic" })
        }
        return out
    }

    function launch(entry) {
        if (entry.app) AppStart.run(entry.app)
        else if (entry.shortcut && !entry.path.endsWith("/")) Quickshell.execDetached(["xdg-open", entry.path])
        else Icons.openFolder(entry.path)
    }
    function context(entry, x, y) {
        const sx = Config.desktopIconSide === "right" ? root.screen.width - margins.right - column.width + x : margins.left + x
        const sy = margins.top + y
        if (entry.app) { Menus.open(Icons.appMenu(entry.app), sx, sy, root.screen); return }
        const path = entry.path
        const list = [{ label: "Open", run: () => root.launch(entry) }]
        if (path.startsWith("/")) {
            list.push({ label: "Quick look", run: () => QuickLook.open(path) })
            if (entry.shortcut) {
                list.push({ label: "Show in folder", run: () => Icons.openFolder(path, true) })
                list.push(Icons.desktopPathAction(path))
            }
            if (entry.shortcut && !path.endsWith("/")) {
                list.push({ label: "Send with RAVEN…", run: () => Raven.offer([path]) })
                list.push(null, ...Locket.fileMenu(path, false, null))
            }
            if (Nox.offered("files")) list.push({ label: "Send to NOX", run: () => Nox.attachPath(path, true) })
        }
        Menus.open(list, sx, sy, root.screen)
    }

    DesktopList {
        id: column
        width: Config.desktopIconSize + 40
        height: Math.min(parent.height, Math.max(0, count * (Config.desktopIconSize + (Config.desktopIconLabels ? 34 : 8) + spacing) - spacing))
        spacing: 14
        anchors.top: parent.top
        anchors.right: Config.desktopIconSide === "right" ? parent.right : undefined
        anchors.left: Config.desktopIconSide === "left" ? parent.left : undefined
        model: root.entries
        onOpenEntry: entry => root.launch(entry)
        onPreviewEntry: entry => QuickLook.open(entry.path)
        onMenuEntry: (entry, x, y) => root.context(entry, x, y)
        delegate: Item {
            id: tile
            required property var modelData
            required property int index
            readonly property bool sel: column.selected === index
            Accessible.role: Accessible.ListItem
            Accessible.name: modelData.name
            Accessible.selected: sel
            Accessible.onPressAction: root.launch(modelData)
            width: Config.desktopIconSize + 40; height: Config.desktopIconSize + (Config.desktopIconLabels ? 34 : 8)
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
                visible: Config.desktopIconLabels
                width: cap.width + 8; height: cap.implicitHeight + 2
                color: tile.sel ? Theme.accent : Theme.bgAlt
                border.width: 1; border.color: Theme.lineDim
                Text {
                    id: cap
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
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
                    column.forceActiveFocus()
                    column.select(tile.index)
                    if (ev.button === Qt.RightButton) {
                        const at = tileMouse.mapToItem(column, ev.x, ev.y)
                        root.context(tile.modelData, at.x, at.y)
                    }
                }
                onDoubleClicked: ev => { if (ev.button === Qt.LeftButton) root.launch(tile.modelData) }
            }
        }
    }
}
