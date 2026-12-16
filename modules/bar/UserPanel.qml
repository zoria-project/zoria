// UserPanel.qml — a panel of your own on any edge of a screen (ROADMAP Open work 7.2), one entry of Config.userPanels:
//   edge     top | bottom | left | right (left and right stand the blocks in a column)
//   float    off the edge by a margin, rounded, only as long as its blocks; otherwise the whole edge
//   align    start | center | end, where a floating panel sits along its edge
//   hide     never | autohide (a thin strip until the pointer comes)
//   reserve  windows keep out of its way
//   blocks   launcher, workspaces, clock, cpu, mem, vol, net, bat, media, apps (the pinned applications),
//            panel:<key> (a button for one of the shell's panels), control, session, spacer, separator
// Made, moved and filled in the desktop's edit mode (modules/desktop/DesktopEditor.qml).
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    required property var modelData            // "id@screen": one panel on one screen
    readonly property string panelId: String(modelData).split("@")[0]
    readonly property var targetScreen: Quickshell.screens.find(s => s.name === String(modelData).split("@").slice(1).join("@")) || null
    readonly property var p: DeskWidgets.panel(panelId)
    readonly property string edge: p && ["top", "bottom", "left", "right"].indexOf(p.edge) >= 0 ? p.edge : "left"
    readonly property bool vertical: edge === "left" || edge === "right"
    readonly property bool floating: !!(p && p.float)
    readonly property string align: p && ["start", "center", "end"].indexOf(p.align) >= 0 ? p.align : "center"
    readonly property bool autohide: !!p && p.hide === "autohide"
    readonly property var blocks: p && Array.isArray(p.blocks) ? p.blocks : []
    readonly property int thick: Math.max(32, Config.barHeight)
    readonly property int gap: floating ? 8 : 0
    readonly property bool open: !autohide || hover.hovered || DeskWidgets.editing
    readonly property int cell: thick - 8

    screen: targetScreen
    visible: !!p && !!targetScreen
    color: "transparent"
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.namespace: "revish-userpanel"
    // it keeps out of the bar's way always, and keeps windows out of its own only when asked to
    exclusionMode: ExclusionMode.Normal
    exclusiveZone: p && p.reserve && !autohide ? thick + gap : 0

    anchors {
        top: edge === "top" || (vertical && (!floating || align === "start"))
        bottom: edge === "bottom" || (vertical && (!floating || align === "end"))
        left: edge === "left" || (!vertical && (!floating || align === "start"))
        right: edge === "right" || (!vertical && (!floating || align === "end"))
    }
    margins { top: gap; bottom: gap; left: gap; right: gap }
    implicitWidth: vertical ? (open ? thick : 4) : list.implicitWidth + 16
    implicitHeight: vertical ? list.implicitHeight + 16 : (open ? thick : 4)

    // where it is on its screen, for the edit mode's outline: inside the band the bar keeps for itself
    readonly property int barBand: Config.barStyle !== "deskpanel" && !Debug.off("bar") ? DeskWidgets.barKeeps : 0
    readonly property rect area: {
        const top = Config.barPosition === "top" ? barBand : 0, bottom = Config.barPosition === "bottom" ? barBand : 0
        const sw = targetScreen ? targetScreen.width : 0, sh = (targetScreen ? targetScreen.height : 0) - top - bottom
        const w = vertical ? thick : (anchors.left && anchors.right ? sw - 2 * gap : implicitWidth)
        const h = vertical ? (anchors.top && anchors.bottom ? sh - 2 * gap : implicitHeight) : thick
        const x = edge === "right" ? sw - gap - w : edge === "left" ? gap : align === "start" || !floating ? gap : align === "end" ? sw - gap - w : (sw - w) / 2
        const y = edge === "bottom" ? sh - gap - h : edge === "top" ? gap : align === "start" || !floating ? gap : align === "end" ? sh - gap - h : (sh - h) / 2
        return Qt.rect(x, y + top, w, h)
    }
    onAreaChanged: if (targetScreen) DeskWidgets.panelArea(panelId, targetScreen.name, area)
    Component.onCompleted: if (targetScreen) DeskWidgets.panelArea(panelId, targetScreen.name, area)

    HoverHandler { id: hover }

    Rectangle {
        anchors.fill: parent
        visible: root.open
        radius: root.floating ? Math.max(Theme.radius, 10) : 0
        color: Theme.glassBar
        border.width: root.floating ? 1 : 0
        border.color: Theme.lineDim
    }
    Rectangle {
        // the strip an autohidden panel leaves
        anchors.fill: parent
        visible: !root.open
        color: Theme.accent
        opacity: 0.5
    }

    Grid {
        id: list
        visible: root.open
        anchors.centerIn: parent
        flow: root.vertical ? Grid.TopToBottom : Grid.LeftToRight
        columns: root.vertical ? 1 : 1000
        spacing: 4
        horizontalItemAlignment: Grid.AlignHCenter
        verticalItemAlignment: Grid.AlignVCenter
        Repeater {
            model: root.blocks
            Loader {
                required property var modelData
                readonly property string kind: String(modelData)
                sourceComponent: kind.startsWith("panel:") ? panelButton
                    : ({ launcher: launcher, workspaces: workspaces, clock: clock, cpu: meter, mem: meter, vol: vol, net: net, bat: bat,
                         media: media, apps: apps, control: control, session: session, spacer: spacer, separator: separator })[kind] || null
            }
        }
    }

    // ---------------------------------------------------------------- blocks
    component Cell: Rectangle {
        id: c
        property string glyph: ""
        property string text: ""
        property bool active: false
        signal clicked()
        signal wheel(int delta)
        width: root.vertical ? root.cell : Math.max(root.cell, label.implicitWidth + (glyph !== "" ? root.cell * 0.7 : 0) + 12)
        height: root.vertical ? Math.max(root.cell, col.implicitHeight + 6) : root.cell
        radius: Math.max(Theme.radius - 2, 4)
        color: c.active ? Theme.accent : tap.containsMouse ? Theme.bgRaised : "transparent"
        Grid {
            id: col
            anchors.centerIn: parent
            flow: root.vertical ? Grid.TopToBottom : Grid.LeftToRight
            columns: root.vertical ? 1 : 2
            spacing: 4
            horizontalItemAlignment: Grid.AlignHCenter
            verticalItemAlignment: Grid.AlignVCenter
            Txt { visible: c.glyph !== ""; text: c.glyph; font.pixelSize: Math.round(root.cell * 0.5); color: c.active ? Theme.onAccent : Theme.barInk }
            Txt { id: label; visible: c.text !== ""; text: c.text; font.pixelSize: root.vertical ? Theme.fontSmall : Theme.fontNormal; color: c.active ? Theme.onAccent : Theme.barInk }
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
            flow: root.vertical ? Grid.TopToBottom : Grid.LeftToRight
            columns: root.vertical ? 1 : KWin.count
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
            SystemClock { id: now; precision: SystemClock.Minutes }
            text: root.vertical ? Qt.formatTime(now.date, "HH\nmm") : Qt.formatTime(now.date, Config.clockFormat || "HH:mm")
            onClicked: Ui.toggleSidebar()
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
            glyph: Theme.gVolume
            text: Audio.muted ? "mute" : Math.round(Audio.volume * 100) + "%"
            onClicked: Audio.toggleMute()
            onWheel: d => Audio.step(d > 0 ? 0.05 : -0.05)
        }
    }
    Component { id: net; Cell { glyph: Theme.gNetwork; text: root.vertical ? "" : (Net.online ? (Net.type === "ethernet" ? "Eth" : "Wi-Fi") : "off"); onClicked: Ui.toggleSidebar() } }
    Component { id: bat; Cell { visible: SysMon.batPct >= 0; glyph: Theme.gBattery; text: SysMon.batPct + "%"; onClicked: Ui.toggleSidebar() } }
    Component {
        id: media
        Cell {
            glyph: Media.playing ? Theme.gPause : Theme.gPlay
            text: root.vertical || !Media.hasTrack ? "" : (Media.title.length > 24 ? Media.title.slice(0, 23) + "…" : Media.title)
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
                const at = s.mapToItem(null, 0, 0)
                Menus.open(Menus.session(), root.area.x + at.x, root.area.y + at.y + (root.edge === "bottom" ? -200 : s.height), root.targetScreen, "session")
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
            flow: root.vertical ? Grid.TopToBottom : Grid.LeftToRight
            columns: root.vertical ? 1 : Math.max(1, Pins.current.length)
            spacing: 2
            Repeater {
                model: Pins.current
                Rectangle {
                    required property string modelData
                    readonly property var entry: DesktopEntries.byId(modelData) || DesktopEntries.heuristicLookup(modelData)
                    width: root.cell; height: root.cell
                    radius: Math.max(Theme.radius - 2, 4)
                    color: appTap.containsMouse ? Theme.bgRaised : "transparent"
                    AppIcon {
                        anchors.centerIn: parent
                        width: Math.round(root.cell * 0.75); height: width
                        source: Icons.resolve(parent.entry ? parent.entry.icon : "", parent.modelData)
                        fallbackText: parent.entry ? parent.entry.name : parent.modelData
                    }
                    MouseArea { id: appTap; anchors.fill: parent; enabled: !DeskWidgets.editing; hoverEnabled: true; onClicked: if (parent.entry) parent.entry.execute() }
                }
            }
        }
    }
    Component { id: spacer; Item { width: root.vertical ? root.cell : root.cell; height: root.cell / 2 } }
    Component { id: separator; Rectangle { width: root.vertical ? root.cell * 0.6 : 1; height: root.vertical ? 1 : root.cell * 0.6; color: Theme.lineDim } }
}
