// DesktopEditor.qml — the desktop's edit mode (ROADMAP Open work 7.1, 7.2), one overlay per screen while
// DeskWidgets.editing, laid out as Plasma 6's: the desktop menu's "Edit Desktop…" opens it.
//
//   toolbar        Add Widgets… · Add Panel ▾ · Configure Desktop and Wallpaper… · Undo · Exit Edit Mode
//   Widgets        the sidebar Add Widgets… opens: search, and a tile per widget; a click puts one on this screen
//   Add Panel      Default Panel, Empty Panel, Side Panel, and whole layouts to start from
//   widgets        drag to move, drag a corner to resize (they snap to a 24 px grid and to each other); a selected one
//                  has a handle beside it: Configure… (a note's text) and Remove
//   panels         the bar, the dock and your own panels are outlined; a click opens the panel's settings beside it:
//                  Position, Alignment, Width, Visibility, Height, the widgets in it, Add Widgets…, Add Spacer, Delete
//                  (the bar and the dock are entries of the same list, DeskWidgets.panels: the bar goes to any edge,
//                  and More Options… orders its groups and the chips of its status island)
//
// Esc or Exit Edit Mode keeps what you made, Ctrl+Z undoes the last change, Delete removes the selected widget. Every
// change is a setting like any other (services/DeskWidgets.qml).
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    required property var modelData
    screen: modelData
    readonly property string screenName: modelData ? modelData.name : ""
    readonly property bool home: DeskWidgets.editScreen === screenName || (modelData === Quickshell.screens[0] && !Quickshell.screens.some(s => s.name === DeskWidgets.editScreen))
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.namespace: "zoria-desktop-edit"
    WlrLayershell.keyboardFocus: home ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.OnDemand

    readonly property color ink: Theme.accent
    readonly property int bandH: DeskWidgets.barKeeps > 0 ? DeskWidgets.barKeeps : Config.barHeight + 2 * Config.barMargin
    readonly property bool hasBar: DeskWidgets.barShown
    readonly property bool hasDock: DeskWidgets.dockShown
    // the band the bar keeps on its edge, on this screen, and what it leaves free on each side
    readonly property string barEdge: DeskWidgets.barEntry.edge
    readonly property var barRect: barEdge === "left" ? { x: 0, y: 0, w: bandH, h: height }
        : barEdge === "right" ? { x: width - bandH, y: 0, w: bandH, h: height }
        : barEdge === "bottom" ? { x: 0, y: height - bandH, w: width, h: bandH } : { x: 0, y: 0, w: width, h: bandH }
    readonly property int barTop: hasBar && barEdge === "top" ? bandH : 0
    readonly property int barBottom: hasBar && barEdge === "bottom" ? bandH : 0
    readonly property int barLeft: hasBar && barEdge === "left" ? bandH : 0
    property bool shelfOpen: false           // the Widgets sidebar (Add Widgets…)
    property bool panelMenu: false           // the Add Panel menu
    property bool sheetMore: false           // the panel settings' rarer part (style, everything the bar shows, order)
    property bool sheetAdding: false         // a panel's list of widgets to add
    property string search: ""
    readonly property var nice: ({ top: "Top", bottom: "Bottom", left: "Left", right: "Right", start: "Left", center: "Center", end: "Right",
        always: "Always Visible", autohide: "Auto Hide", dodge: "Dodge Windows", cover: "Windows Go Below",
        floating: "Floating", shelf: "Shelf", nextstep: "Tiles", taskstrip: "Task strip", none: "No dock",
        hud: "Console", taskbar: "Taskbar", plasma: "Floating panel", frontpanel: "Front panel", workbench: "Title strip", attache: "Attaché",
        launcher: "Application Launcher", workspaces: "Pager", apps: "Pinned Applications", clock: "Digital Clock", cpu: "CPU Load",
        mem: "Memory", vol: "Volume", net: "Network", bat: "Battery", media: "Media Player", control: "Quick Settings",
        session: "Leave", spacer: "Spacer", separator: "Separator",
        bt: "Bluetooth", mic: "Microphone", kbd: "Keyboard Layout", clip: "Clipboard", shot: "Screenshot", nite: "Night Light", tray: "Tray",
        transient: "Notices", status: "System Tray", tail: "Clock", load: "System Load", tasks: "Task Manager" })
    function niceName(k) { k = String(k); return k.startsWith("panel:") ? (Panels.entry(k.slice(6)) || { label: k.slice(6) }).label : (nice[k] || k) }
    // the room a column of the editor has down to the bar (or the screen's edge)
    function roomBelow(top) { return height - top - 16 - barBottom - 34 }
    // the width the panels of your own take on the left edge of this screen, so the shelf stands beside them
    readonly property real leftClear: {
        let w = barLeft
        for (const p of DeskWidgets.userPanels) {
            const r = DeskWidgets.panelAreas[p.id + "@" + screenName]
            if (r && p.edge === "left") w = Math.max(w, r.x + r.w)
        }
        return w
    }
    readonly property var dockRect: hasDock ? { x: dockOutline.x, y: dockOutline.y, w: dockOutline.width, h: dockOutline.height } : null
    property var guideX: []
    property var guideY: []

    readonly property var barBlocks: ["launcher", "workspaces", "overview", "media", "cpu", "mem", "gpu", "temp", "timer", "downloads",
        "awake", "net", "bt", "vol", "mic", "bat", "kbd", "clip", "shot", "nite", "rec", "game", "tray", "panels", "admin", "control", "clock", "session"]
    function toggleBlock(name) {
        const has = Config.barModules.indexOf(name) >= 0
        // the bar draws its blocks in its own order; keep this list in it
        const next = barBlocks.filter(b => b === name ? !has : Config.barModules.indexOf(b) >= 0)
        DeskWidgets.setSetting("barModules", next)
    }
    function freeSpot(kind) {
        const k = DeskWidgets.kindOf(kind)
        const mine = DeskWidgets.items.filter(w => DeskWidgets.shownOn(screenName, w))
        const left = (shelfOpen ? 340 : 60) + barLeft, top = barTop + 90
        for (let y = top; y + k.h < height - 120; y += DeskWidgets.grid * 2)
            for (let x = left; x + k.w < width - 360; x += DeskWidgets.grid * 2)
                if (!mine.some(o => x < o.x + o.w + 12 && x + k.w + 12 > o.x && y < o.y + o.h + 12 && y + k.h + 12 > o.y))
                    return { x, y }
        return { x: left + mine.length * 24, y: top + mine.length * 24 }
    }

    Item {
        id: keys
        anchors.fill: parent
        focus: true
        Keys.onPressed: ev => {
            if (ev.key === Qt.Key_Escape) { DeskWidgets.leave(); ev.accepted = true }
            else if (ev.key === Qt.Key_Z && (ev.modifiers & Qt.ControlModifier)) { DeskWidgets.undo(); ev.accepted = true }
            else if ((ev.key === Qt.Key_Delete || ev.key === Qt.Key_Backspace) && DeskWidgets.item(DeskWidgets.selected) && !noteText.activeFocus) {
                DeskWidgets.remove(DeskWidgets.selected); ev.accepted = true
            }
        }
    }
    Component.onCompleted: keys.forceActiveFocus()

    // the dimmed desktop and its grid; a click on it selects nothing
    Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.35) }
    Canvas {
        anchors.fill: parent
        visible: DeskWidgets.snap
        opacity: 0.35
        onPaint: {
            const ctx = getContext("2d"), g = DeskWidgets.grid
            ctx.reset()
            ctx.fillStyle = String(root.ink)
            for (let x = g; x < width; x += g) for (let y = g; y < height; y += g) ctx.fillRect(x, y, 1.5, 1.5)
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }
    MouseArea { anchors.fill: parent; onPressed: { DeskWidgets.selected = ""; keys.forceActiveFocus() } }

    // the bar and the dock, outlined where they are
    Rectangle {
        visible: root.hasBar
        x: root.barRect.x; y: root.barRect.y; width: root.barRect.w; height: root.barRect.h
        color: Qt.rgba(root.ink.r, root.ink.g, root.ink.b, DeskWidgets.selected === "bar" ? 0.22 : 0.08)
        border.width: DeskWidgets.selected === "bar" ? 2 : 1
        border.color: root.ink
        Rectangle {
            // its name on a tab outside the bar, so it hides nothing of it
            x: root.barEdge === "left" ? parent.width : root.barEdge === "right" ? -width : 12
            y: root.barEdge === "bottom" ? -height : root.barEdge === "top" ? parent.height : 12
            width: barTag.implicitWidth + 16; height: barTag.implicitHeight + 6
            color: root.ink
            Txt { id: barTag; anchors.centerIn: parent; text: "Bar"; color: Theme.onAccent; font.bold: true; font.pixelSize: Theme.fontSmall }
        }
        MouseArea { anchors.fill: parent; onPressed: DeskWidgets.selected = "bar" }
    }
    Rectangle {
        id: dockOutline
        visible: root.hasDock
        readonly property int count: Math.max(3, (Config.dockPins || []).length + 2)
        readonly property bool upright: Config.dockStyle === "nextstep"          // that dock stands at the right edge
        readonly property int along: count * (Config.dockIconSize + 14) + 24
        width: upright ? Config.dockIconSize + 26 : Math.min(parent.width * 0.6, along)
        height: upright ? Math.min(parent.height * 0.8, along) : Config.dockIconSize + 26
        x: upright ? parent.width - width - 8 : (parent.width - width) / 2
        y: upright ? 24 : parent.height - height - 8 - root.barBottom
        radius: Math.max(Theme.radius, 8)
        color: Qt.rgba(root.ink.r, root.ink.g, root.ink.b, DeskWidgets.selected === "dock" ? 0.22 : 0.08)
        border.width: DeskWidgets.selected === "dock" ? 2 : 1
        border.color: root.ink
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter; y: -height
            width: dockTag.implicitWidth + 16; height: dockTag.implicitHeight + 6
            color: root.ink
            Txt { id: dockTag; anchors.centerIn: parent; text: "Dock"; color: Theme.onAccent; font.bold: true; font.pixelSize: Theme.fontSmall }
        }
        MouseArea { anchors.fill: parent; onPressed: DeskWidgets.selected = "dock" }
    }

    // your own panels, outlined where they report they are (modules/bar/UserPanel.qml)
    Repeater {
        model: DeskWidgets.userPanels.map(p => p.id)
        Rectangle {
            required property string modelData
            readonly property var r: DeskWidgets.panelAreas[modelData + "@" + root.screenName] || null
            readonly property bool picked: DeskWidgets.selected === "panel:" + modelData
            visible: !!r
            x: r ? r.x - 2 : 0; y: r ? r.y - 2 : 0; width: r ? r.w + 4 : 0; height: r ? r.h + 4 : 0
            radius: Math.max(Theme.radius, 8)
            color: Qt.rgba(root.ink.r, root.ink.g, root.ink.b, picked ? 0.22 : 0.08)
            border.width: picked ? 2 : 1; border.color: root.ink
            MouseArea { anchors.fill: parent; onPressed: { DeskWidgets.selected = "panel:" + parent.modelData; keys.forceActiveFocus() } }
        }
    }

    // the widgets of this screen
    Repeater {
        model: DeskWidgets.items.filter(w => DeskWidgets.shownOn(root.screenName, w))
        Item {
            id: box
            required property var modelData
            readonly property bool picked: DeskWidgets.selected === modelData.id
            // while the pointer drags it, the box moves alone; the list is written once, when it lets go
            property var moved: null
            readonly property var r: moved || modelData
            function finish() { if (moved) { const m = moved; moved = null; DeskWidgets.commit(modelData.id, { x: m.x, y: m.y, w: m.w, h: m.h }) } }
            x: r.x; y: r.y; width: r.w; height: r.h
            z: picked ? 1 : 0
            DeskWidget { anchors.fill: parent; model: box.modelData; live: false }
            Rectangle {
                anchors.fill: parent; anchors.margins: -3
                color: "transparent"; radius: Math.max(Theme.radius, 6) + 3
                border.width: box.picked ? 2 : 1
                border.color: box.picked ? root.ink : Theme.fgDim
            }
            Txt {
                visible: box.picked
                anchors.right: parent.right; anchors.bottom: parent.top; anchors.bottomMargin: 6
                text: box.r.w + " × " + box.r.h
                color: root.ink; font.pixelSize: Theme.fontSmall
            }
            // move
            MouseArea {
                anchors.fill: parent
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property point start
                property var from
                onPressed: ev => {
                    DeskWidgets.selected = box.modelData.id
                    keys.forceActiveFocus()
                    start = mapToItem(root.contentItem, ev.x, ev.y)
                    from = { x: box.modelData.x, y: box.modelData.y, w: box.modelData.w, h: box.modelData.h }
                }
                onPositionChanged: ev => {
                    if (!pressed) return
                    const p = mapToItem(root.contentItem, ev.x, ev.y)
                    let r = { x: from.x + p.x - start.x, y: from.y + p.y - start.y, w: from.w, h: from.h }
                    r.x = Math.max(0, Math.min(root.width - r.w, r.x)); r.y = Math.max(0, Math.min(root.height - r.h, r.y))
                    r = DeskWidgets.snapRect(box.modelData.id, r, root.screenName, root.width, root.height)
                    const g = DeskWidgets.guides(box.modelData.id, r, root.screenName, root.width, root.height)
                    root.guideX = g.x; root.guideY = g.y
                    box.moved = r
                }
                onReleased: { root.guideX = []; root.guideY = []; box.finish() }
            }
            // resize from any corner
            Repeater {
                model: [[0, 0], [1, 0], [0, 1], [1, 1]]
                Rectangle {
                    required property var modelData
                    readonly property int sx: modelData[0]
                    readonly property int sy: modelData[1]
                    visible: box.picked
                    width: 12; height: 12
                    x: sx * box.width - 6; y: sy * box.height - 6
                    color: Theme.bg; border.width: 2; border.color: root.ink
                    MouseArea {
                        anchors.fill: parent; anchors.margins: -4
                        cursorShape: (parent.sx === parent.sy) ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                        property point start
                        property var from
                        onPressed: ev => { start = mapToItem(root.contentItem, ev.x, ev.y); from = { x: box.modelData.x, y: box.modelData.y, w: box.modelData.w, h: box.modelData.h } }
                        onPositionChanged: ev => {
                            if (!pressed) return
                            const p = mapToItem(root.contentItem, ev.x, ev.y), dx = p.x - start.x, dy = p.y - start.y
                            const m = DeskWidgets.minSize, g = DeskWidgets.snap ? DeskWidgets.grid : 1
                            let w = parent.sx ? from.w + dx : from.w - dx
                            let h = parent.sy ? from.h + dy : from.h - dy
                            w = Math.max(m, Math.round(w / g) * g); h = Math.max(m, Math.round(h / g) * g)
                            const x = parent.sx ? from.x : from.x + from.w - w
                            const y = parent.sy ? from.y : from.y + from.h - h
                            box.moved = { x, y, w, h }
                        }
                        onReleased: box.finish()
                    }
                }
            }
        }
    }
    // the lines a widget being moved has snapped to
    Repeater { model: root.guideX; Rectangle { required property real modelData; x: modelData; y: 0; width: 1; height: root.height; color: Theme.live } }
    Repeater { model: root.guideY; Rectangle { required property real modelData; y: modelData; x: 0; height: 1; width: root.width; color: Theme.live } }


    // ---------------------------------------------------------------- the parts of Plasma's edit mode
    // a button of the toolbar and the sheets: an icon and words, lit when it is the one in use
    component Tool: Rectangle {
        id: tool
        property string glyph: ""
        property string text: ""
        property bool on: false
        property bool danger: false
        property bool leftAligned: false             // a row of a menu: its words from the left
        signal clicked()
        implicitWidth: toolRow.implicitWidth + 20
        implicitHeight: 32
        radius: Math.max(Theme.radius - 2, 5)
        color: on ? Qt.rgba(root.ink.r, root.ink.g, root.ink.b, 0.25) : toolTap.containsMouse ? Theme.bgRaised : "transparent"
        border.width: on ? 1 : 0; border.color: root.ink
        Row {
            id: toolRow
            anchors.verticalCenter: parent.verticalCenter
            x: tool.leftAligned ? 10 : (parent.width - width) / 2
            spacing: 7
            Txt { visible: tool.glyph !== ""; text: tool.glyph; font.pixelSize: Theme.fontNormal + 3; color: tool.danger ? Theme.critical : Theme.fg; anchors.verticalCenter: parent.verticalCenter }
            Txt { visible: tool.text !== ""; text: tool.text; color: tool.danger ? Theme.critical : Theme.fg; anchors.verticalCenter: parent.verticalCenter }
        }
        MouseArea { id: toolTap; anchors.fill: parent; hoverEnabled: true; onClicked: tool.clicked() }
    }
    // a row of the panel settings: its name on the left, its choices on the right
    component Option: Row {
        property string name: ""
        default property alias choices: optChoices.data
        spacing: 10
        Txt { width: 92; text: parent.name; color: Theme.fgDim; horizontalAlignment: Text.AlignRight; anchors.verticalCenter: parent.verticalCenter }
        Flow { id: optChoices; width: 440; spacing: 4 }
    }
    component Card: Rectangle {
        radius: Math.max(Theme.radius, 8)
        color: Theme.surface
        border.width: 1; border.color: Theme.line
        MouseArea { anchors.fill: parent }        // a click in it is not a click on the desktop
    }

    // ---------------------------------------------------------------- the toolbar (Plasma's, at the top of the screen)
    Card {
        id: toolbar
        visible: root.home
        // centred on what the Widgets sidebar leaves free, as Plasma moves the desktop aside for it
        readonly property real free: shelf.visible ? shelf.x + shelf.width : 0
        x: free + (root.width - free - width) / 2
        y: root.barTop + 12
        width: tools.implicitWidth + 16; height: tools.implicitHeight + 12
        Row {
            id: tools
            anchors.centerIn: parent
            spacing: 4
            Tool { id: addWidgets; glyph: Theme.g(0xF0415); text: "Add Widgets…"; on: root.shelfOpen; onClicked: { root.shelfOpen = !root.shelfOpen; root.panelMenu = false } }
            Tool { id: addPanel; glyph: Theme.g(0xF06FC); text: "Add Panel ▾"; on: root.panelMenu; onClicked: root.panelMenu = !root.panelMenu }
            Tool { glyph: Theme.g(0xF02E9); text: "Configure Desktop and Wallpaper…"; onClicked: { DeskWidgets.leave(); Settings.openDomain("WALLPAPER") } }
            Rectangle { width: 1; height: 22; color: Theme.lineDim; anchors.verticalCenter: parent.verticalCenter }
            Tool { glyph: Theme.g(0xF054C); opacity: DeskWidgets.history.length ? 1 : 0.4; onClicked: DeskWidgets.undo() }
            Tool { glyph: Theme.g(0xF012C); text: "Exit Edit Mode"; on: true; onClicked: DeskWidgets.leave() }
        }
    }

    // ---------------------------------------------------------------- Add Panel ▾
    Card {
        id: panelMenuCard
        visible: root.panelMenu && root.home
        x: toolbar.x + addPanel.x + 8
        y: toolbar.y + toolbar.height + 6
        width: 280; height: pmCol.implicitHeight + 16
        Column {
            id: pmCol
            x: 8; y: 8; width: parent.width - 16
            spacing: 2
            Repeater {
                model: [
                    { text: "Default Panel", glyph: 0xF06FC, run: () => DeskWidgets.addPanel(DeskWidgets.userPanels.some(p => p.edge === "bottom") ? "top" : "bottom", "default") },
                    { text: "Empty Panel", glyph: 0xF06FC, run: () => DeskWidgets.addPanel(DeskWidgets.userPanels.some(p => p.edge === "top") ? "bottom" : "top", "empty") },
                    { text: "Side Panel", glyph: 0xF06FC, run: () => DeskWidgets.addPanel(DeskWidgets.userPanels.some(p => p.edge === "left") ? "right" : "left", "side") }
                ]
                Tool { required property var modelData; width: pmCol.width; leftAligned: true; glyph: Theme.g(modelData.glyph); text: modelData.text; onClicked: { modelData.run(); root.panelMenu = false } }
            }
            Rectangle { width: pmCol.width; height: 1; color: Theme.lineDim }
            Txt { text: "Start from a layout"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; leftPadding: 10; topPadding: 4; bottomPadding: 2 }
            Repeater {
                model: DeskWidgets.layouts
                Tool { required property var modelData; width: pmCol.width; leftAligned: true; text: modelData.label; onClicked: { DeskWidgets.applyLayout(modelData.key); root.panelMenu = false } }
            }
        }
    }

    // ---------------------------------------------------------------- the Widgets sidebar (Add Widgets…)
    Card {
        id: shelf
        visible: root.shelfOpen && root.home
        x: root.leftClear + 8
        y: root.barTop + 8
        width: 330
        height: root.height - y - 8 - root.barBottom
        Column {
            id: shelfCol
            x: 14; y: 14; width: parent.width - 28
            spacing: 10
            Row {
                width: parent.width
                Txt { text: "Widgets"; font.pixelSize: Theme.fontLarge + 2; font.bold: true; width: parent.width - 32 }
                Tool { glyph: Theme.gClose; onClicked: root.shelfOpen = false }
            }
            Rectangle {
                width: parent.width; height: 32
                radius: Math.max(Theme.radius - 2, 5)
                color: Theme.bgAlt; border.width: 1; border.color: searchBox.activeFocus ? root.ink : Theme.lineDim
                Txt { x: 10; anchors.verticalCenter: parent.verticalCenter; text: Theme.g(0xF0349); color: Theme.fgDim }
                TextInput {
                    id: searchBox
                    x: 32; width: parent.width - 42; anchors.verticalCenter: parent.verticalCenter
                    color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal
                    onTextChanged: root.search = text.toLowerCase()
                    Keys.onEscapePressed: { text = ""; keys.forceActiveFocus() }
                }
                Txt { x: 32; anchors.verticalCenter: parent.verticalCenter; visible: searchBox.text === ""; text: "Search…"; color: Theme.fgFaint }
            }
            Grid {
                columns: 2; spacing: 8
                Repeater {
                    model: DeskWidgets.kinds.filter(k => root.search === "" || (k.label + " " + k.desc).toLowerCase().indexOf(root.search) >= 0)
                    Rectangle {
                        required property var modelData
                        width: (shelfCol.width - 8) / 2; height: 118
                        radius: Math.max(Theme.radius - 2, 6)
                        color: tileTap.containsMouse ? Theme.bgRaised : Theme.bgAlt
                        border.width: tileTap.containsMouse ? 1 : 0; border.color: root.ink
                        Column {
                            anchors.centerIn: parent; width: parent.width - 16; spacing: 4
                            Txt { anchors.horizontalCenter: parent.horizontalCenter; text: Theme.g(({ clock: 0xF0954, system: 0xF0322, media: 0xF075A, graph: 0xF0128, note: 0xF039B })[modelData.kind] || 0xF0415); font.pixelSize: 34; color: root.ink }
                            Txt { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: modelData.label; font.bold: true; elide: Text.ElideRight }
                            Txt { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: modelData.desc; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight }
                        }
                        MouseArea {
                            id: tileTap
                            anchors.fill: parent; hoverEnabled: true
                            onClicked: { const p = root.freeSpot(modelData.kind); DeskWidgets.add(modelData.kind, root.screenName, p.x, p.y) }
                        }
                    }
                }
            }
            Tool { text: DeskWidgets.snap ? "Snap to grid: on" : "Snap to grid: off"; on: DeskWidgets.snap; onClicked: DeskWidgets.snap = !DeskWidgets.snap }
        }
    }

    // ---------------------------------------------------------------- the handle beside a selected widget
    Card {
        id: handle
        readonly property var widget: DeskWidgets.item(DeskWidgets.selected)
        readonly property bool shown: !!widget && DeskWidgets.shownOn(root.screenName, widget)
        property bool editing: false
        visible: shown
        onWidgetChanged: editing = false
        readonly property bool toLeft: !!widget && widget.x + widget.w + 60 > root.width
        x: !widget ? 0 : toLeft ? widget.x - width - 10 : widget.x + widget.w + 10
        y: !widget ? 0 : widget.y
        width: hCol.implicitWidth + 12; height: hCol.implicitHeight + 12
        Column {
            id: hCol
            x: 6; y: 6; spacing: 2
            Tool { visible: !!handle.widget && handle.widget.kind === "note"; glyph: Theme.g(0xF0493); on: handle.editing; onClicked: handle.editing = !handle.editing }
            Tool { glyph: Theme.g(0xF01B4); danger: true; onClicked: DeskWidgets.remove(DeskWidgets.selected) }
        }
    }
    // Configure… of a note: its text
    Card {
        visible: handle.shown && handle.editing
        x: handle.toLeft ? handle.x - width - 8 : handle.x + handle.width + 8
        y: handle.y
        width: 300; height: 150
        TextEdit {
            id: noteText
            anchors.fill: parent; anchors.margins: 12
            color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal
            wrapMode: TextEdit.Wrap; selectByMouse: true
            readonly property string stored: handle.widget && handle.widget.kind === "note" ? (handle.widget.text || "") : ""
            onStoredChanged: if (!activeFocus) text = stored
            onActiveFocusChanged: if (!activeFocus && handle.widget && text !== stored) DeskWidgets.commit(handle.widget.id, { text: text })
            Keys.onEscapePressed: keys.forceActiveFocus()
        }
    }

    // ---------------------------------------------------------------- the panel settings (the bar, the dock, a panel of yours)
    Card {
        id: sheet
        readonly property string sel: DeskWidgets.selected
        readonly property bool isBar: sel === "bar"
        readonly property bool isDock: sel === "dock"
        // the entry of the panel list it sets (DeskWidgets.panels: the bar, the dock or one of yours), and one of yours
        readonly property string panelId: isBar || isDock ? sel : sel.startsWith("panel:") ? sel.slice(6) : ""
        readonly property var entry: panelId !== "" ? DeskWidgets.panel(panelId) : null
        readonly property var panel: entry && entry.kind === "panel" ? entry : null
        // the panel's place on this screen, and the edge it stands on
        readonly property var target: isBar ? root.barRect
            : isDock ? root.dockRect
            : panel ? (DeskWidgets.panelAreas[panelId + "@" + root.screenName] || null) : null
        readonly property string edge: isDock ? "bottom" : entry ? entry.edge : "bottom"
        onSelChanged: { root.sheetMore = false; root.sheetAdding = false }
        visible: !!target && root.home
        width: sheetCol.implicitWidth + 32
        height: Math.min(sheetCol.implicitHeight + 28, root.height - 40)
        x: !target ? 0 : edge === "left" ? target.x + target.w + 10 : edge === "right" ? target.x - width - 10
            : Math.max(10, Math.min(root.width - width - 10, target.x + target.w / 2 - width / 2))
        y: !target ? 0 : edge === "top" ? target.y + target.h + 10 : edge === "bottom" ? target.y - height - 10
            : Math.max(10, Math.min(root.height - height - 10, target.y + target.h / 2 - height / 2))
        Flickable {
            anchors.fill: parent; anchors.margins: 14
            contentHeight: sheetCol.implicitHeight; clip: true
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: sheetCol
                spacing: 9
                Txt {
                    text: sheet.isBar ? "Panel Settings · the bar" : sheet.isDock ? "Panel Settings · the dock" : "Panel Settings"
                    font.bold: true; font.pixelSize: Theme.fontNormal + 1
                }
                // ---- Position
                Option {
                    name: "Position"
                    Repeater {
                        model: sheet.isDock ? ["bottom", "right"] : ["top", "bottom", "left", "right"]
                        Tool {
                            required property string modelData
                            text: root.niceName(modelData); on: !!sheet.entry && sheet.entry.edge === modelData
                            onClicked: DeskWidgets.setPanel(sheet.panelId, { edge: modelData })
                        }
                    }
                }
                // ---- Width (and where a panel that fits its content sits)
                Option {
                    visible: !!sheet.panel
                    name: "Width"
                    Tool { text: "Fit Content"; on: !!(sheet.panel || {}).float; onClicked: DeskWidgets.setPanel(sheet.panelId, { float: true }) }
                    Tool { text: "Fill Width"; on: !(sheet.panel || {}).float; onClicked: DeskWidgets.setPanel(sheet.panelId, { float: false }) }
                }
                Option {
                    visible: !!sheet.panel && !!sheet.panel.float
                    name: "Alignment"
                    Repeater {
                        model: ["start", "center", "end"]
                        Tool { required property string modelData; text: (sheet.panel && (sheet.panel.edge === "left" || sheet.panel.edge === "right")) ? ({ start: "Top", center: "Center", end: "Bottom" })[modelData] : root.niceName(modelData)
                               on: (sheet.panel || {}).align === modelData; onClicked: DeskWidgets.setPanel(sheet.panelId, { align: modelData }) }
                    }
                }
                // ---- the bar: one panel or floating pieces, and floating off the edge
                Option {
                    visible: sheet.isBar
                    name: "Style"
                    Tool { text: "One Panel"; on: !Config.barIslands; onClicked: DeskWidgets.setPanel("bar", { pieces: false }) }
                    Tool { text: "Separate Pieces"; on: Config.barIslands; onClicked: DeskWidgets.setPanel("bar", { pieces: true }) }
                }
                Option {
                    visible: sheet.isBar
                    name: "Floating"
                    Tool { text: "Floating"; on: Config.barMargin > 0; onClicked: DeskWidgets.setPanel("bar", { float: true }) }
                    Tool { text: "Attached"; on: Config.barMargin === 0; onClicked: DeskWidgets.setPanel("bar", { float: false }) }
                }
                // ---- Visibility
                Option {
                    visible: !sheet.isBar
                    name: "Visibility"
                    Repeater {
                        model: sheet.isDock ? ["always", "autohide", "dodge", "cover"] : ["always", "autohide", "cover"]
                        Tool {
                            required property string modelData
                            text: root.niceName(modelData)
                            readonly property string now: sheet.isDock ? Config.dockVisibility
                                : !sheet.panel ? "" : sheet.panel.hide === "autohide" ? "autohide" : sheet.panel.reserve ? "always" : "cover"
                            on: now === modelData
                            onClicked: sheet.isDock ? DeskWidgets.setPanel("dock", { hide: modelData })
                                : DeskWidgets.setPanel(sheet.panelId, { hide: modelData === "autohide" ? "autohide" : "never", reserve: modelData === "always" })
                        }
                    }
                }
                // ---- Height (the bar) or icon size (the dock)
                Option {
                    visible: sheet.isBar || sheet.isDock
                    name: sheet.isDock ? "Icon size" : "Height"
                    Tool { text: "−"; onClicked: sheet.isDock ? DeskWidgets.setPanel("dock", { iconSize: Math.max(20, Config.baseDockIconSize - 4) }) : DeskWidgets.setPanel("bar", { height: Math.max(24, Config.baseBarHeight - 2) }) }
                    Txt { width: 40; height: 32; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; text: sheet.isDock ? Config.baseDockIconSize : Config.baseBarHeight }
                    Tool { text: "+"; onClicked: sheet.isDock ? DeskWidgets.setPanel("dock", { iconSize: Math.min(72, Config.baseDockIconSize + 4) }) : DeskWidgets.setPanel("bar", { height: Math.min(80, Config.baseBarHeight + 2) }) }
                }
                // ---- the widgets in one of your panels: move, take out, add
                Option {
                    visible: !!sheet.panel
                    name: "Widgets"
                    Repeater {
                        model: sheet.panel ? sheet.panel.blocks : []
                        Rectangle {
                            required property var modelData
                            required property int index
                            width: chip.implicitWidth + 8; height: 32
                            radius: Math.max(Theme.radius - 2, 5)
                            color: Theme.bgAlt
                            Row {
                                id: chip
                                anchors.centerIn: parent; spacing: 0
                                Tool { implicitWidth: 22; text: "‹"; visible: index > 0; onClicked: DeskWidgets.moveBlock(sheet.panelId, index, -1) }
                                Txt { text: root.niceName(modelData); anchors.verticalCenter: parent.verticalCenter; leftPadding: 4; rightPadding: 4 }
                                Tool { implicitWidth: 22; text: "›"; visible: sheet.panel && index < sheet.panel.blocks.length - 1; onClicked: DeskWidgets.moveBlock(sheet.panelId, index, 1) }
                                Tool { implicitWidth: 22; glyph: Theme.gClose; onClicked: DeskWidgets.removeBlock(sheet.panelId, index) }
                            }
                        }
                    }
                    Txt { visible: !!sheet.panel && sheet.panel.blocks.length === 0; text: "empty: add widgets to it"; color: Theme.fgFaint; height: 32; verticalAlignment: Text.AlignVCenter }
                }
                Option {
                    visible: !!sheet.panel && root.sheetAdding
                    name: ""
                    Repeater { model: DeskWidgets.blockKinds.filter(k => k !== "spacer"); Tool { required property string modelData; text: "+ " + root.niceName(modelData); onClicked: DeskWidgets.addBlock(sheet.panelId, modelData) } }
                }
                // ---- the bar's and the dock's rarer settings
                Option {
                    visible: (sheet.isBar || sheet.isDock) && root.sheetMore
                    name: "Look"
                    Repeater {
                        model: sheet.isDock ? ["floating", "shelf", "nextstep", "taskstrip", "none"] : ["hud", "taskbar", "plasma", "frontpanel", "workbench", "attache"]
                        Tool { required property string modelData; text: root.niceName(modelData); on: (sheet.isDock ? Config.dockStyle : Config.barStyle) === modelData
                               onClicked: DeskWidgets.setPanel(sheet.panelId, { style: modelData }) }
                    }
                }
                Option {
                    visible: sheet.isBar && root.sheetMore
                    name: "Shows"
                    Repeater { model: root.barBlocks; Tool { required property string modelData; text: modelData; on: Config.barModules.indexOf(modelData) >= 0; onClicked: root.toggleBlock(modelData) } }
                }
                Option {
                    visible: sheet.isBar && root.sheetMore
                    name: "Order"
                    Repeater {
                        model: Config.barGroups.slice().sort((a, b) => DeskWidgets.orderIndex(a) - DeskWidgets.orderIndex(b))
                        Rectangle {
                            required property string modelData
                            required property int index
                            width: orderRow.implicitWidth + 8; height: 32
                            radius: Math.max(Theme.radius - 2, 5)
                            color: Theme.bgAlt
                            Row {
                                id: orderRow
                                anchors.centerIn: parent
                                Tool { implicitWidth: 22; text: "‹"; visible: index > 0; onClicked: DeskWidgets.moveGroup(modelData, -1) }
                                Txt { text: root.niceName(modelData); anchors.verticalCenter: parent.verticalCenter; leftPadding: 4; rightPadding: 4 }
                                Tool { implicitWidth: 22; text: "›"; visible: index < Config.barGroups.length - 1; onClicked: DeskWidgets.moveGroup(modelData, 1) }
                            }
                        }
                    }
                }
                // the chips of the status island, in their order (Config.barStatusOrder)
                Option {
                    visible: sheet.isBar && root.sheetMore
                    name: "Status"
                    Repeater {
                        model: Config.barStatusChips.slice().sort((a, b) => DeskWidgets.chipIndex(a) - DeskWidgets.chipIndex(b))
                        Rectangle {
                            required property string modelData
                            required property int index
                            width: chipOrderRow.implicitWidth + 8; height: 32
                            radius: Math.max(Theme.radius - 2, 5)
                            color: Theme.bgAlt
                            opacity: Config.barModules.indexOf(modelData) >= 0 ? 1 : 0.5        // not shown on the bar now
                            Row {
                                id: chipOrderRow
                                anchors.centerIn: parent
                                Tool { implicitWidth: 22; text: "‹"; visible: index > 0; onClicked: DeskWidgets.moveChip(modelData, -1) }
                                Txt { text: root.niceName(modelData); anchors.verticalCenter: parent.verticalCenter; leftPadding: 4; rightPadding: 4 }
                                Tool { implicitWidth: 22; text: "›"; visible: index < Config.barStatusChips.length - 1; onClicked: DeskWidgets.moveChip(modelData, 1) }
                            }
                        }
                    }
                }
                // ---- the buttons along the bottom, as Plasma's
                Rectangle { width: sheetCol.width; height: 1; color: Theme.lineDim }
                Row {
                    spacing: 6
                    Tool { visible: !!sheet.panel; glyph: Theme.g(0xF0415); text: "Add Widgets…"; on: root.sheetAdding; onClicked: root.sheetAdding = !root.sheetAdding }
                    Tool { visible: !!sheet.panel; text: "Add Spacer"; onClicked: DeskWidgets.addBlock(sheet.panelId, "spacer") }
                    Tool { visible: sheet.isBar || sheet.isDock; glyph: Theme.g(0xF0493); text: root.sheetMore ? "Fewer Options" : "More Options…"; on: root.sheetMore; onClicked: root.sheetMore = !root.sheetMore }
                    Tool { visible: !!sheet.panel; glyph: Theme.g(0xF01B4); text: "Delete Panel"; danger: true; onClicked: DeskWidgets.removePanel(sheet.panelId) }
                }
            }
        }
    }
}
