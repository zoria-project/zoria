// DeskPanel.qml — HALCYON's front panel (`config.barStyle: "deskpanel"`; PRESETS D49): the desk of an old Unix workstation.
// Not a bar across the screen but one chunky box in the middle of its bottom edge, every control a raised tile: the
// time and the date, the applications you keep at hand (and whatever else runs), the four workspaces as named keys in
// the middle, the application menu, the tray, the control centre, and LOCK and EXIT at the end. A tile sinks while it
// is held and stays sunk while its application has the keyboard. It is as wide as what is on it, never the screen.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: panel
    required property var modelData
    screen: modelData

    readonly property var snowEdge: ({ x: box.x, w: box.width, y: screen ? screen.height - Config.barInset - box.height : 0 })
    readonly property int tile: Math.max(40, Config.barHeight - 16)       // a tile's side
    readonly property int edge: Math.max(1, Config.bevelDepth)
    readonly property color face: Theme.bgRaised
    readonly property color light: Theme.bevelLight.a > 0 ? Theme.bevelLight : Qt.lighter(face, 1.42)
    readonly property color dark: Theme.bevelDark.a > 0 ? Theme.bevelDark : Qt.darker(face, 1.72)

    anchors { bottom: true; left: true; right: true }
    margins.bottom: Config.barInset
    implicitHeight: Config.barHeight
    exclusiveZone: Config.barHeight
    color: "transparent"
    mask: Region { item: box }                    // only the box takes the pointer: the desktop beside it stays the desktop's
    WlrLayershell.namespace: "dock"
    WlrLayershell.layer: WlrLayer.Top
    IdleInhibitor { window: panel; enabled: Compositor.nativeSession && SleepLock.lit }

    property date now: new Date()
    Timer { interval: 10000; running: true; repeat: true; triggeredOnStart: true; onTriggered: panel.now = new Date() }

    // what stands on the desk: the pinned applications in their order, then the ones that run without a pin
    readonly property var apps: {
        DesktopEntries.applications.values
        const out = [], seen = {}
        const classOf = id => String(id).replace(/\.desktop$/, "").toLowerCase()
        for (const id of Pins.current) {
            const entry = DesktopEntries.byId(id) || DesktopEntries.byId(String(id).replace(/\.desktop$/, ""))
            const cls = classOf(id)
            if (seen[cls]) continue
            seen[cls] = true
            out.push({ cls: cls, entry: entry, name: entry ? entry.name : cls, pinned: true })
        }
        for (const w of Windows.dockWindows) {
            if (seen[w.cls]) continue
            seen[w.cls] = true
            const entry = DesktopEntries.byId(w.cls) || DesktopEntries.heuristicLookup(w.cls)
            out.push({ cls: w.cls, entry: entry, name: entry ? entry.name : w.cls, pinned: false })
        }
        return out
    }
    function windowsOf(cls) { return Windows.dockWindows.filter(w => w.cls === cls) }
    function activeCls() {
        const a = Windows.activeId
        const w = a ? Windows.windows.find(x => x.id === a) : null
        return w ? w.cls : ""
    }
    // a click: the application's window (the next one, if it is in front already), else a start
    function press(app) {
        const ws = windowsOf(app.cls)
        if (ws.length === 0) { if (app.entry) AppStart.run(app.entry); return }
        const at = ws.findIndex(w => w.id === Windows.activeId)
        Windows.activate(ws[(at + 1) % ws.length].id)
    }

    // ---- one raised tile; `held` sinks it
    component Tile: Rectangle {
        id: t
        property bool held: false
        property bool sunk: held || press.pressed
        property string tip: ""
        signal clicked()
        signal menu()
        implicitWidth: panel.tile
        implicitHeight: panel.tile
        color: press.containsMouse && !sunk ? Qt.lighter(panel.face, 1.05) : sunk ? Qt.darker(panel.face, 1.06) : panel.face
        Accessible.role: Accessible.Button
        Accessible.name: tip
        Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.right: parent.right; height: panel.edge; color: t.sunk ? panel.dark : panel.light }
        Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: panel.edge; color: t.sunk ? panel.dark : panel.light }
        Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: panel.edge; color: t.sunk ? panel.light : panel.dark }
        Rectangle { anchors.top: parent.top; anchors.right: parent.right; anchors.bottom: parent.bottom; width: panel.edge; color: t.sunk ? panel.light : panel.dark }
        MouseArea {
            id: press
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: ev => { if (ev.button === Qt.RightButton) t.menu(); else { t.clicked() } }
        }
    }
    // the ribbed grip at either end
    component Grip: Item {
        implicitWidth: 8
        implicitHeight: panel.tile
        Column {
            anchors.fill: parent
            spacing: 2
            Repeater {
                model: Math.floor(parent.height / 4)
                Rectangle { width: 8; height: 2; color: panel.dark; opacity: 0.55 }
            }
        }
    }

    Rectangle {
        id: box
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: Math.min(parent.width, row.implicitWidth + 2 * (panel.edge + 6))
        height: Config.barHeight
        color: Theme.bgAlt
        Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.right: parent.right; height: panel.edge; color: panel.light }
        Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: panel.edge; color: panel.light }
        Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: panel.edge; color: panel.dark }
        Rectangle { anchors.top: parent.top; anchors.right: parent.right; anchors.bottom: parent.bottom; width: panel.edge; color: panel.dark }

        RowLayout {
            id: row
            anchors.centerIn: parent
            spacing: 5

            Grip {}

            Tile {                                 // the time; a click opens the control centre, where the calendar is
                implicitWidth: Math.max(panel.tile, clockText.implicitWidth + 14, dateText.implicitWidth + 12)
                tip: "Clock"
                onClicked: Ui.toggleSidebar()
                Column {
                    anchors.centerIn: parent
                    spacing: 0
                    Text {
                        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        id: clockText
                        anchors.horizontalCenter: parent.horizontalCenter
                        textFormat: Text.PlainText
                        text: Qt.formatDateTime(panel.now, Config.clockFormat || "HH:mm")
                        color: Theme.fg
                        font.family: Theme.fontDisplay
                        font.pixelSize: Theme.fontLarge
                        font.bold: true
                    }
                    Text {
                        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        id: dateText
                        anchors.horizontalCenter: parent.horizontalCenter
                        textFormat: Text.PlainText
                        text: Qt.formatDateTime(panel.now, "ddd d MMM")
                        color: Theme.fgDim
                        font.family: Theme.font
                        font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                    }
                }
            }

            Repeater {                             // the applications on the desk
                model: panel.apps
                Tile {
                    id: appTile
                    required property var modelData
                    readonly property int open: panel.windowsOf(modelData.cls).length
                    tip: modelData.name
                    held: open > 0 && panel.activeCls() === modelData.cls
                    onClicked: panel.press(modelData)
                    // a right click opens the application's menu (pin or unpin, its windows, close); it changes nothing
                    // by itself (the user, 2026-12-10: a stray right click took applications off the panel)
                    onMenu: {
                        const key = modelData.entry ? String(modelData.entry.id) : modelData.cls, app = modelData
                        const ws = panel.windowsOf(app.cls)
                        const list = []
                        if (app.entry) list.push({ label: ws.length ? "New Window" : "Open", run: () => AppStart.run(app.entry) })
                        list.push({ label: Pins.has(key) ? "Unpin from the Panel" : "Pin to the Panel", run: () => Pins.toggle(key) })
                        if (ws.length) {
                            const w = ws.find(x => x.id === Windows.activeId) || ws[0]
                            list.push(null)
                            list.push({ label: Windows.isMinimized(w.id) ? "Show" : "Minimize", run: () => { if (Windows.isMinimized(w.id)) Windows.activate(w.id); else Windows.minimize(w.id) } })
                            list.push({ label: ws.length > 1 ? "Close All " + ws.length : "Close", run: () => { for (const x of ws) Windows.closeWindow(x.id) } })
                        }
                        const at = appTile.mapToItem(null, 0, 0)
                        Menus.open(list, at.x, 100000, panel.screen)
                    }
                    Column {
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: appTile.open > 0 ? -2 : 0
                        spacing: 1
                        AppIcon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            visible: Config.taskIcons
                            width: Math.max(12, panel.tile - 16 - (Config.taskNames ? 13 : 0))
                            height: width
                            source: Config.taskIcons ? Icons.resolve(appTile.modelData.entry ? appTile.modelData.entry.icon : "", appTile.modelData.cls) : ""
                            fallbackText: appTile.modelData.name
                        }
                        Txt {
                            visible: Config.taskNames
                            width: panel.tile - 8
                            horizontalAlignment: Text.AlignHCenter
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            text: appTile.modelData.name
                        }
                    }
                    Row {                          // one mark a window, under the picture
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: panel.edge + 2
                        spacing: 2
                        Repeater {
                            model: Math.min(4, appTile.open)
                            Rectangle { width: 5; height: 3; color: Theme.accent }
                        }
                    }
                }
            }

            Rectangle {                            // the workspaces: named keys in a sunken well, the one in front held down
                implicitWidth: keys.implicitWidth + 2 * (panel.edge + 3)
                implicitHeight: panel.tile
                color: Qt.darker(Theme.bgAlt, 1.08)
                Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.right: parent.right; height: panel.edge; color: panel.dark }
                Rectangle { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: panel.edge; color: panel.dark }
                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: panel.edge; color: panel.light }
                Rectangle { anchors.top: parent.top; anchors.right: parent.right; anchors.bottom: parent.bottom; width: panel.edge; color: panel.light }
                Grid {
                    id: keys
                    anchors.centerIn: parent
                    columns: Math.ceil(KWin.count / 2)
                    spacing: 3
                    readonly property var words: ["One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine", "Ten"]
                    readonly property var named: Config.workspaceNames.split(",").map(s => s.trim()).filter(s => s !== "")
                    Repeater {
                        model: KWin.count
                        Tile {
                            id: key
                            required property int index
                            readonly property bool front: index + 1 === KWin.current
                            implicitWidth: Math.max(54, keyText.implicitWidth + 16)
                            implicitHeight: Math.floor((panel.tile - 2 * (panel.edge + 3) - 3) / 2)
                            held: front
                            color: front ? Theme.accent : panel.face
                            tip: "Workspace " + (index + 1)
                            onClicked: KWin.switchTo(index + 1)
                            Text {
                                id: keyText
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: keys.named[key.index] || keys.words[key.index] || String(key.index + 1)
                                color: key.front ? Theme.onAccent : Theme.fg
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSmall
                                font.bold: key.front
                            }
                        }
                    }
                }
            }

            Tile {                                 // every application
                tip: "Applications"
                held: Ui.launcher
                onClicked: Shortcuts.run("ui:launcher")
                Text { anchors.centerIn: parent; text: Theme.g(0xF003B); color: Theme.fg; font.family: Theme.font; font.pixelSize: panel.tile * 0.46 }
            }
            Tile {                                 // the panels of the shell
                tip: "Panels"
                onClicked: Shortcuts.run("ui:menu")
                Text { anchors.centerIn: parent; text: Theme.g(0xF0A1D); color: Theme.fg; font.family: Theme.font; font.pixelSize: panel.tile * 0.46 }
            }
            Tile {                                 // the control centre: sound, network, notices
                tip: "Control centre"
                held: Ui.sidebar
                onClicked: Ui.toggleSidebar()
                Text { anchors.centerIn: parent; text: Theme.g(0xF0493); color: Theme.fg; font.family: Theme.font; font.pixelSize: panel.tile * 0.46 }
                Rectangle {                        // notices waiting
                    visible: Notifs.history.length > 0
                    anchors.right: parent.right; anchors.top: parent.top
                    anchors.margins: panel.edge + 2
                    width: 7; height: 7
                    color: Theme.accent
                }
            }

            Tray {                                 // small keys in two rows, like the workspace keys beside them
                visible: Config.barHas("tray")
                Layout.alignment: Qt.AlignVCenter
                barWindow: panel
                keys: true
                keySide: Math.floor((panel.tile - 3) / 2)
                keyEdge: panel.edge
                keyFace: panel.face
                keyLight: panel.light
                keyDark: panel.dark
            }

            Column {                               // lock above, exit below
                spacing: 3
                Tile {
                    implicitWidth: 44
                    implicitHeight: Math.floor((panel.tile - 3) / 2)
                    tip: "Lock"
                    onClicked: Compositor.lock()
                    Text { anchors.centerIn: parent; text: Theme.gLock; color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal }
                }
                Tile {
                    implicitWidth: 44
                    implicitHeight: Math.floor((panel.tile - 3) / 2)
                    tip: "Exit"
                    onClicked: Shortcuts.run("ui:session")
                    Text { anchors.centerIn: parent; text: "EXIT"; color: Theme.fg; font.family: Theme.font; font.pixelSize: Math.max(9, Theme.fontSmall - 2); font.bold: true }
                }
            }

            Grip {}
        }
    }
}
