// PanelBlock.qml — one block of a panel of your own (modules/bar/UserPanel.qml) or of the dock (modules/dock/Dock.qml), by
// its name: launcher, workspaces, clock, cpu, mem, vol, net, bat, media, apps, control, session, spacer, separator, and
// panel:<key>, a button for one of the shell's panels. What holds it (host) says how it stands: vertical, cell (its side),
// ink, edge, targetScreen, opened(popup), pop(popup), onScreen(item), and keeps in cells the blocks its popups hang from.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

Loader {
    id: root
    required property var host
    required property string kind
    sourceComponent: kind.startsWith("panel:") ? panelButton
        : ({ launcher: launcher, workspaces: workspaces, clock: clock, cpu: meter, mem: meter, vol: vol, net: net, bat: bat,
             media: media, apps: apps, control: control, session: session, spacer: spacer, separator: separator })[kind] || null

    component Cell: Rectangle {
        id: c
        property string glyph: ""
        property string text: ""
        property bool active: false
        signal clicked()
        signal wheel(int delta)
        width: root.host.vertical ? root.host.cell : Math.max(root.host.cell, label.implicitWidth + (glyph !== "" ? root.host.cell * 0.7 : 0) + 12)
        height: root.host.vertical ? Math.max(root.host.cell, col.implicitHeight + 6) : root.host.cell
        radius: Math.max(Theme.radius - 2, 4)
        color: c.active ? Theme.accent : tap.containsMouse ? Theme.bgRaised : "transparent"
        Grid {
            id: col
            anchors.centerIn: parent
            flow: root.host.vertical ? Grid.TopToBottom : Grid.LeftToRight
            columns: root.host.vertical ? 1 : 2
            spacing: 4
            horizontalItemAlignment: Grid.AlignHCenter
            verticalItemAlignment: Grid.AlignVCenter
            Txt { visible: c.glyph !== ""; text: c.glyph; font.pixelSize: Math.round(root.host.cell * 0.5); color: c.active ? Theme.onAccent : root.host.ink }
            Txt { id: label; visible: c.text !== ""; text: c.text; font.pixelSize: root.host.vertical ? Theme.fontSmall : Theme.fontNormal; color: c.active ? Theme.onAccent : root.host.ink }
        }
        MouseArea {
            id: tap
            anchors.fill: parent
            enabled: !DeskWidgets.editing
            hoverEnabled: true
            onClicked: c.clicked()
            onWheel: ev => c.wheel(ev.angleDelta.y)
        }
    }

    Component { id: launcher; Cell { glyph: Theme.gApps; active: Ui.launcher && Ui.launcherPrefix === ""; onClicked: Ui.toggleLauncher() } }
    Component {
        id: workspaces
        Grid {
            flow: root.host.vertical ? Grid.TopToBottom : Grid.LeftToRight
            columns: root.host.vertical ? 1 : KWin.count
            spacing: 2
            Repeater {
                model: KWin.count
                Cell { required property int index; text: String(index + 1); active: KWin.current === index + 1; onClicked: KWin.switchTo(index + 1) }
            }
        }
    }
    Component {
        id: clock
        Cell {
            id: clockBlock
            SystemClock { id: now; precision: SystemClock.Minutes }
            text: root.host.vertical ? Qt.formatTime(now.date, "HH\nmm") : Qt.formatTime(now.date, Config.clockFormat || "HH:mm")
            active: root.host.opened("calendar")
            onClicked: root.host.pop("calendar")
            Component.onCompleted: root.host.cells = Object.assign({}, root.host.cells, { clock: clockBlock })
            Component.onDestruction: if (root.host && root.host.cells.clock === clockBlock) root.host.cells = Object.assign({}, root.host.cells, { clock: null })
        }
    }
    Component {
        id: meter
        Cell {
            readonly property bool cpu: parent && parent.kind === "cpu"
            glyph: cpu ? Theme.gCpu : Theme.gMemory
            text: Math.round((cpu ? SysMon.cpu : SysMon.mem) * 100) + "%"
            onClicked: Ui.toggleAdmin()
        }
    }
    Component {
        id: vol
        Cell {
            id: volBlock
            glyph: Theme.gVolume
            text: Audio.muted ? "mute" : Math.round(Audio.volume * 100) + "%"
            active: root.host.opened("audio")
            onClicked: root.host.pop("audio")
            onWheel: d => Audio.step(d > 0 ? 0.05 : -0.05)
            Component.onCompleted: root.host.cells = Object.assign({}, root.host.cells, { vol: volBlock })
            Component.onDestruction: if (root.host && root.host.cells.vol === volBlock) root.host.cells = Object.assign({}, root.host.cells, { vol: null })
        }
    }
    Component {
        id: net
        Cell {
            id: netBlock
            glyph: Theme.gNetwork; text: root.host.vertical ? "" : (Net.online ? (Net.type === "ethernet" ? "Eth" : "Wi-Fi") : "off")
            active: root.host.opened("net")
            onClicked: root.host.pop("net")
            Component.onCompleted: root.host.cells = Object.assign({}, root.host.cells, { net: netBlock })
            Component.onDestruction: if (root.host && root.host.cells.net === netBlock) root.host.cells = Object.assign({}, root.host.cells, { net: null })
        }
    }
    Component {
        id: bat
        Cell {
            id: batBlock
            visible: SysMon.batPct >= 0; glyph: Theme.gBattery; text: SysMon.batPct + "%"
            active: root.host.opened("battery")
            onClicked: root.host.pop("battery")
            Component.onCompleted: root.host.cells = Object.assign({}, root.host.cells, { bat: batBlock })
            Component.onDestruction: if (root.host && root.host.cells.bat === batBlock) root.host.cells = Object.assign({}, root.host.cells, { bat: null })
        }
    }

    Component {
        id: media
        Cell {
            glyph: Media.playing ? Theme.gPause : Theme.gPlay
            text: root.host.vertical || !Media.hasTrack ? "" : (Media.title.length > 24 ? Media.title.slice(0, 23) + "…" : Media.title)
            onClicked: Media.toggle()
            onWheel: d => d > 0 ? Media.previous() : Media.next()
        }
    }
    Component { id: control; Cell { glyph: Theme.gControl; active: Ui.sidebar; onClicked: Ui.toggleSidebar() } }
    Component {
        id: session
        Cell {
            id: s
            glyph: Theme.gPower
            onClicked: {
                const at = root.host.onScreen(s)
                Menus.open(Menus.session(), at.x, at.y + (root.host.edge === "bottom" ? -200 : s.height), root.host.targetScreen, "session")
            }
        }
    }
    Component {
        id: panelButton
        Cell {
            readonly property string key: parent ? parent.kind.slice(6) : ""
            readonly property var entry: Panels.all.find(x => x.key === key) || null
            visible: !!entry && !Panels.off(key)
            glyph: entry ? Theme.g(entry.glyph) : ""
            active: Panels.isOpen(key)
            onClicked: Panels.toggle(key)
        }
    }
    Component {
        id: apps
        Grid {
            flow: root.host.vertical ? Grid.TopToBottom : Grid.LeftToRight
            columns: root.host.vertical ? 1 : Math.max(1, Pins.current.length)
            spacing: 2
            Repeater {
                model: Pins.current
                Rectangle {
                    required property string modelData
                    readonly property var entry: DesktopEntries.byId(modelData) || DesktopEntries.heuristicLookup(modelData)
                    width: root.host.cell; height: root.host.cell
                    radius: Math.max(Theme.radius - 2, 4)
                    color: appTap.containsMouse ? Theme.bgRaised : "transparent"
                    AppIcon {
                        anchors.centerIn: parent
                        width: Math.round(root.host.cell * 0.75); height: width
                        source: Icons.resolve(parent.entry ? parent.entry.icon : "", parent.modelData)
                        fallbackText: parent.entry ? parent.entry.name : parent.modelData
                    }
                    MouseArea { id: appTap; anchors.fill: parent; enabled: !DeskWidgets.editing; hoverEnabled: true; onClicked: if (parent.entry) AppStart.run(parent.entry) }
                }
            }
        }
    }
    // on a panel with a length of its own the spacers share what is left (host.spare)
    Component { id: spacer; Item { width: root.host.vertical ? root.host.cell : Math.max(root.host.cell, root.host.spare || 0); height: root.host.vertical ? Math.max(root.host.cell / 2, root.host.spare || 0) : root.host.cell / 2 } }
    Component { id: separator; Rectangle { width: root.host.vertical ? root.host.cell * 0.6 : 1; height: root.host.vertical ? 1 : root.host.cell * 0.6; color: Theme.lineDim } }
}
