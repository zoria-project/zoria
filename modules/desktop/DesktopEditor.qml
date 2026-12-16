// DesktopEditor.qml — the desktop's edit mode (ROADMAP Open work 7.1), one overlay per screen while
// DeskWidgets.editing. A left click on the empty desktop opens it (Config.desktopLeftClick), and so does the desktop
// menu's "Edit Desktop…".
//
//   toolbar    EDIT DESKTOP · + Widget (the shelf) · Snap · Undo · Done
//   shelf      the widgets that can be put on the desktop; a click puts one in a free spot of this screen
//   widgets    drag to move, drag a corner to resize; they snap to a 24 px grid and to each other's edges and centres
//   bar, dock  outlined where they are; a click selects them for the inspector, and so do your own panels
//   + Panel    a panel of your own on a free edge (the shelf has one button per edge, and LAYOUTS to start from)
//   inspector  the selected widget (its text, Remove), the bar (edge, islands, height, margin, construction, blocks)
//              or the dock (construction, mode, icon size)
//
// Esc or Done keeps what you made, Ctrl+Z undoes the last change, Delete removes the selected widget. Every change is
// a setting like any other (services/DeskWidgets.qml).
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
    readonly property bool home: DeskWidgets.editScreen === screenName || !Quickshell.screens.some(s => s.name === DeskWidgets.editScreen)
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.namespace: "revish-desktop-edit"
    WlrLayershell.keyboardFocus: home ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.OnDemand

    readonly property color ink: Theme.accent
    readonly property int bandH: DeskWidgets.barKeeps > 0 ? DeskWidgets.barKeeps : Config.barHeight + 2 * Config.barMargin
    readonly property bool hasBar: Config.barStyle !== "deskpanel" && !Debug.off("bar")
    readonly property bool hasDock: !Debug.off("dock") && (Config.desktopLayout === "panel+dock" || Config.desktopLayout === "separate")
        && Config.dockStyle !== "none" && Config.dockStyle !== "taskstrip" && Config.barStyle !== "deskpanel"
    property bool shelfOpen: true
    // the room a column of the editor has down to the bar (or the screen's edge)
    function roomBelow(top) { return height - top - 16 - (Config.barPosition === "bottom" && hasBar ? bandH + 34 : 34) }
    // the width the panels of your own take on the left edge of this screen, so the shelf stands beside them
    readonly property real leftClear: {
        let w = 0
        for (const p of DeskWidgets.panels) {
            const r = DeskWidgets.panelAreas[p.id + "@" + screenName]
            if (r && p.edge === "left") w = Math.max(w, r.x + r.w)
        }
        return w
    }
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
        const left = shelfOpen ? 340 : 60, top = (Config.barPosition === "top" ? bandH : 0) + 90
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
        x: 0; width: parent.width; height: root.bandH
        y: Config.barPosition === "bottom" ? parent.height - height : 0
        color: Qt.rgba(root.ink.r, root.ink.g, root.ink.b, DeskWidgets.selected === "bar" ? 0.22 : 0.08)
        border.width: DeskWidgets.selected === "bar" ? 2 : 1
        border.color: root.ink
        Rectangle {
            // its name on a tab outside the bar, so it hides nothing of it
            x: 12; y: Config.barPosition === "bottom" ? -height : parent.height
            width: barTag.implicitWidth + 16; height: barTag.implicitHeight + 6
            color: root.ink
            Txt { id: barTag; anchors.centerIn: parent; text: "BAR · click to set"; color: Theme.onAccent; font.bold: true; font.pixelSize: Theme.fontSmall }
        }
        MouseArea { anchors.fill: parent; onPressed: DeskWidgets.selected = "bar" }
    }
    Rectangle {
        visible: root.hasDock
        readonly property int count: Math.max(3, (Config.dockPins || []).length + 2)
        width: Math.min(parent.width * 0.6, count * (Config.dockIconSize + 14) + 24)
        height: Config.dockIconSize + 26
        x: (parent.width - width) / 2
        y: parent.height - height - 8 - (Config.barPosition === "bottom" && root.hasBar ? root.bandH : 0)
        radius: Math.max(Theme.radius, 8)
        color: Qt.rgba(root.ink.r, root.ink.g, root.ink.b, DeskWidgets.selected === "dock" ? 0.22 : 0.08)
        border.width: DeskWidgets.selected === "dock" ? 2 : 1
        border.color: root.ink
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter; y: -height
            width: dockTag.implicitWidth + 16; height: dockTag.implicitHeight + 6
            color: root.ink
            Txt { id: dockTag; anchors.centerIn: parent; text: "DOCK · click to set"; color: Theme.onAccent; font.bold: true; font.pixelSize: Theme.fontSmall }
        }
        MouseArea { anchors.fill: parent; onPressed: DeskWidgets.selected = "dock" }
    }

    // your own panels, outlined where they report they are (modules/bar/UserPanel.qml)
    Repeater {
        model: DeskWidgets.panels.map(p => p.id)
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

    // ---------------------------------------------------------------- toolbar
    Rectangle {
        id: toolbar
        anchors.horizontalCenter: parent.horizontalCenter
        y: (Config.barPosition === "top" && root.hasBar ? root.bandH : 0) + 14
        width: bar.implicitWidth + 28; height: bar.implicitHeight + 14
        radius: height / 2
        color: Theme.surface
        border.width: 2; border.color: root.ink
        Row {
            id: bar
            anchors.centerIn: parent
            spacing: 8
            Txt { text: "EDIT DESKTOP"; color: root.ink; font.bold: true; anchors.verticalCenter: parent.verticalCenter; rightPadding: 8 }
            Btn { label: "+ Widget"; active: root.shelfOpen; onClicked: root.shelfOpen = !root.shelfOpen }
            Btn { label: "+ Panel"; onClicked: DeskWidgets.addPanel(["left", "right", "top", "bottom"].find(e => !DeskWidgets.panels.some(p => p.edge === e)) || "left") }
            Btn { label: DeskWidgets.snap ? "Snap: on" : "Snap: off"; onClicked: DeskWidgets.snap = !DeskWidgets.snap }
            Btn { label: "Undo"; opacity: DeskWidgets.history.length ? 1 : 0.5; onClicked: DeskWidgets.undo() }
            Btn { label: "Done"; active: true; onClicked: DeskWidgets.leave() }
        }
    }

    // ---------------------------------------------------------------- shelf
    Rectangle {
        id: shelf
        visible: root.shelfOpen
        x: root.leftClear + 16; y: toolbar.y + toolbar.height + 16
        width: 280; height: Math.min(shelfCol.implicitHeight + 28, root.roomBelow(y))
        radius: Math.max(Theme.radius, 8)
        color: Theme.surface; border.width: 1; border.color: Theme.lineDim
        MouseArea { anchors.fill: parent }       // a click between the rows is not a click on the desktop
        Flickable {
            anchors.fill: parent; anchors.margins: 14
            contentHeight: shelfCol.implicitHeight; clip: true
            boundsBehavior: Flickable.StopAtBounds
        Column {
            id: shelfCol
            width: parent.width
            spacing: 8
            Txt { text: "WIDGETS"; font.bold: true; color: root.ink }
            Txt { width: parent.width; text: "Click one to put it on this screen."; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap }
            Repeater {
                model: DeskWidgets.kinds
                Rectangle {
                    required property var modelData
                    width: shelfCol.width; height: kindCol.implicitHeight + 14
                    radius: Math.max(Theme.radius - 2, 4)
                    color: kindTap.containsMouse ? Theme.bgRaised : Theme.bgAlt
                    Column {
                        id: kindCol
                        x: 10; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 20
                        Txt { text: modelData.label }
                        Txt { width: parent.width; text: modelData.desc; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                    }
                    MouseArea {
                        id: kindTap
                        anchors.fill: parent; hoverEnabled: true
                        onClicked: { const p = root.freeSpot(modelData.kind); DeskWidgets.add(modelData.kind, root.screenName, p.x, p.y) }
                    }
                }
            }
            Txt { text: "PANELS"; font.bold: true; color: root.ink; topPadding: 6 }
            Txt { width: parent.width; text: "A new panel of your own on the edge you click."; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap }
            Flow {
                width: parent.width; spacing: 6
                Repeater { model: ["top", "bottom", "left", "right"]; Btn { required property string modelData; label: modelData; onClicked: DeskWidgets.addPanel(modelData) } }
            }
            Txt { text: "LAYOUTS"; font.bold: true; color: root.ink; topPadding: 6 }
            Repeater {
                model: DeskWidgets.layouts
                Rectangle {
                    required property var modelData
                    width: shelfCol.width; height: layoutTxt.implicitHeight + 12
                    radius: Math.max(Theme.radius - 2, 4)
                    color: layoutTap.containsMouse ? Theme.bgRaised : Theme.bgAlt
                    Txt { id: layoutTxt; x: 10; width: parent.width - 20; anchors.verticalCenter: parent.verticalCenter; text: modelData.label + "  ·  " + modelData.desc; elide: Text.ElideRight; font.pixelSize: Theme.fontSmall }
                    MouseArea { id: layoutTap; anchors.fill: parent; hoverEnabled: true; onClicked: DeskWidgets.applyLayout(modelData.key) }
                }
            }
        }
        }
    }

    // ---------------------------------------------------------------- inspector
    Rectangle {
        id: inspector
        readonly property var widget: DeskWidgets.item(DeskWidgets.selected)
        readonly property string panelId: DeskWidgets.selected.startsWith("panel:") ? DeskWidgets.selected.slice(6) : ""
        readonly property var panel: panelId !== "" ? DeskWidgets.panel(panelId) : null
        visible: DeskWidgets.selected !== "" && (DeskWidgets.selected === "bar" || DeskWidgets.selected === "dock" || !!panel || (!!widget && DeskWidgets.shownOn(root.screenName, widget)))
        // on the side away from the widget it sets, so it never covers it
        readonly property bool onLeft: (!!widget && widget.x + widget.w / 2 > root.width / 2) || (!!panel && panel.edge === "right")
        x: onLeft ? (shelf.visible ? shelf.x + shelf.width + 16 : 16) : root.width - width - 16
        y: toolbar.y + toolbar.height + 16
        width: 320; height: Math.min(insCol.implicitHeight + 28, root.roomBelow(y))
        radius: Math.max(Theme.radius, 8)
        color: Theme.surface; border.width: 1; border.color: root.ink
        MouseArea { anchors.fill: parent }
        Flickable {
            anchors.fill: parent; anchors.margins: 14
            contentHeight: insCol.implicitHeight; clip: true
            boundsBehavior: Flickable.StopAtBounds
        Column {
            id: insCol
            width: parent.width
            spacing: 10

            Txt {
                font.bold: true; color: root.ink
                text: DeskWidgets.selected === "bar" ? "BAR" : DeskWidgets.selected === "dock" ? "DOCK"
                    : inspector.panel ? "PANEL · " + inspector.panel.edge.toUpperCase()
                    : inspector.widget ? (DeskWidgets.kindOf(inspector.widget.kind).label.toUpperCase()) : ""
            }

            // a widget
            Column {
                visible: !!inspector.widget
                width: parent.width; spacing: 10
                Txt { text: inspector.widget ? inspector.widget.x + ", " + inspector.widget.y + " · " + inspector.widget.w + " × " + inspector.widget.h : ""; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                Rectangle {
                    visible: !!inspector.widget && inspector.widget.kind === "note"
                    width: parent.width; height: 110
                    color: Theme.bgAlt; border.width: 1; border.color: noteText.activeFocus ? root.ink : Theme.lineDim
                    radius: Math.max(Theme.radius - 2, 4)
                    TextEdit {
                        id: noteText
                        anchors.fill: parent; anchors.margins: 8
                        color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal
                        wrapMode: TextEdit.Wrap; selectByMouse: true
                        readonly property string stored: inspector.widget && inspector.widget.kind === "note" ? (inspector.widget.text || "") : ""
                        onStoredChanged: if (!activeFocus) text = stored
                        Component.onCompleted: text = stored
                        onActiveFocusChanged: if (!activeFocus && inspector.widget && text !== stored) DeskWidgets.commit(inspector.widget.id, { text })
                        Keys.onEscapePressed: keys.forceActiveFocus()
                    }
                }
                Btn { label: "Remove"; danger: true; onClicked: DeskWidgets.remove(DeskWidgets.selected) }
            }

            // the bar
            Column {
                visible: DeskWidgets.selected === "bar"
                width: parent.width; spacing: 8
                Txt { text: "Edge"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                Row {
                    spacing: 6
                    Repeater { model: ["top", "bottom"]; Btn { required property string modelData; label: modelData; active: Config.barPosition === modelData; onClicked: DeskWidgets.setSetting("barPosition", modelData) } }
                    Btn { label: "islands"; active: Config.barIslands; onClicked: DeskWidgets.setSetting("barIslands", !Config.barIslands) }
                }
                Row {
                    spacing: 6
                    Txt { width: 70; text: "Height"; color: Theme.fgDim; anchors.verticalCenter: parent.verticalCenter }
                    Btn { label: "−"; onClicked: DeskWidgets.setSetting("barHeight", Math.max(24, Config.baseBarHeight - 2)) }
                    Txt { width: 34; horizontalAlignment: Text.AlignHCenter; text: Config.baseBarHeight; anchors.verticalCenter: parent.verticalCenter }
                    Btn { label: "+"; onClicked: DeskWidgets.setSetting("barHeight", Math.min(80, Config.baseBarHeight + 2)) }
                }
                Row {
                    spacing: 6
                    Txt { width: 70; text: "Margin"; color: Theme.fgDim; anchors.verticalCenter: parent.verticalCenter }
                    Btn { label: "−"; onClicked: DeskWidgets.setSetting("barMargin", Math.max(0, Config.barMargin - 2)) }
                    Txt { width: 34; horizontalAlignment: Text.AlignHCenter; text: Config.barMargin; anchors.verticalCenter: parent.verticalCenter }
                    Btn { label: "+"; onClicked: DeskWidgets.setSetting("barMargin", Math.min(32, Config.barMargin + 2)) }
                }
                Txt { text: "Construction"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                Flow {
                    width: parent.width; spacing: 6
                    Repeater { model: ["hud", "taskbar", "plasma", "frontpanel", "workbench", "attache"]; Btn { required property string modelData; label: modelData; active: Config.barStyle === modelData; onClicked: DeskWidgets.setSetting("barStyle", modelData) } }
                }
                Txt { text: "Blocks"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                Flow {
                    width: parent.width; spacing: 5
                    Repeater { model: root.barBlocks; Btn { required property string modelData; label: modelData; active: Config.barModules.indexOf(modelData) >= 0; onClicked: root.toggleBlock(modelData) } }
                }
                Txt { text: "Groups, left to right"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                Flow {
                    width: parent.width; spacing: 4
                    Repeater {
                        model: Config.barGroups.slice().sort((a, b) => DeskWidgets.orderIndex(a) - DeskWidgets.orderIndex(b))
                        Row {
                            required property string modelData
                            required property int index
                            spacing: 1
                            Btn { label: "‹"; visible: index > 0; onClicked: DeskWidgets.moveGroup(modelData, -1) }
                            Btn { label: modelData; quiet: true }
                            Btn { label: "›"; visible: index < Config.barGroups.length - 1; onClicked: DeskWidgets.moveGroup(modelData, 1) }
                        }
                    }
                }
            }

            // one of your panels
            Column {
                visible: !!inspector.panel
                width: parent.width; spacing: 8
                Txt { text: "Edge"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                Flow {
                    width: parent.width; spacing: 6
                    Repeater { model: ["top", "bottom", "left", "right"]; Btn { required property string modelData; label: modelData; active: (inspector.panel || {}).edge === modelData; onClicked: DeskWidgets.setPanel(inspector.panelId, { edge: modelData }) } }
                }
                Flow {
                    width: parent.width; spacing: 6
                    Btn { label: "floating"; active: !!(inspector.panel || {}).float; onClicked: DeskWidgets.setPanel(inspector.panelId, { float: !(inspector.panel || {}).float }) }
                    Btn { label: "autohide"; active: (inspector.panel || {}).hide === "autohide"; onClicked: DeskWidgets.setPanel(inspector.panelId, { hide: (inspector.panel || {}).hide === "autohide" ? "never" : "autohide" }) }
                    Btn { label: "reserve space"; active: !!(inspector.panel || {}).reserve; onClicked: DeskWidgets.setPanel(inspector.panelId, { reserve: !(inspector.panel || {}).reserve }) }
                }
                Row {
                    visible: !!(inspector.panel || {}).float
                    spacing: 6
                    Txt { text: "Along"; color: Theme.fgDim; anchors.verticalCenter: parent.verticalCenter; width: 50 }
                    Repeater { model: ["start", "center", "end"]; Btn { required property string modelData; label: modelData; active: (inspector.panel || {}).align === modelData; onClicked: DeskWidgets.setPanel(inspector.panelId, { align: modelData }) } }
                }
                Txt { text: "Blocks: ‹ › move, × takes out"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                Flow {
                    width: parent.width; spacing: 4
                    Repeater {
                        model: inspector.panel ? inspector.panel.blocks : []
                        Row {
                            required property var modelData
                            required property int index
                            spacing: 1
                            Btn { label: "‹"; visible: index > 0; onClicked: DeskWidgets.moveBlock(inspector.panelId, index, -1) }
                            Btn { label: String(modelData); quiet: true }
                            Btn { label: "›"; visible: inspector.panel && index < inspector.panel.blocks.length - 1; onClicked: DeskWidgets.moveBlock(inspector.panelId, index, 1) }
                            Btn { label: "×"; onClicked: DeskWidgets.removeBlock(inspector.panelId, index) }
                        }
                    }
                }
                Txt { text: "Add"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                Flow {
                    width: parent.width; spacing: 4
                    Repeater { model: DeskWidgets.blockKinds; Btn { required property string modelData; label: "+ " + modelData; onClicked: DeskWidgets.addBlock(inspector.panelId, modelData) } }
                }
                Btn { label: "Remove panel"; danger: true; onClicked: DeskWidgets.removePanel(inspector.panelId) }
            }

            // the dock
            Column {
                visible: DeskWidgets.selected === "dock"
                width: parent.width; spacing: 8
                Txt { text: "Construction"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                Flow {
                    width: parent.width; spacing: 6
                    Repeater { model: ["floating", "shelf", "nextstep", "taskstrip", "none"]; Btn { required property string modelData; label: modelData; active: Config.dockStyle === modelData; onClicked: DeskWidgets.setSetting("dockStyle", modelData) } }
                }
                Txt { text: "Shows"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                Flow {
                    width: parent.width; spacing: 6
                    Repeater { model: ["always", "autohide", "dodge", "cover"]; Btn { required property string modelData; label: modelData; active: Config.dockVisibility === modelData; onClicked: DeskWidgets.setSetting("dockVisibility", modelData) } }
                }
                Row {
                    spacing: 6
                    Txt { width: 70; text: "Icons"; color: Theme.fgDim; anchors.verticalCenter: parent.verticalCenter }
                    Btn { label: "−"; onClicked: DeskWidgets.setSetting("dockIconSize", Math.max(20, Config.baseDockIconSize - 4)) }
                    Txt { width: 34; horizontalAlignment: Text.AlignHCenter; text: Config.baseDockIconSize; anchors.verticalCenter: parent.verticalCenter }
                    Btn { label: "+"; onClicked: DeskWidgets.setSetting("dockIconSize", Math.min(72, Config.baseDockIconSize + 4)) }
                }
            }
        }
        }
    }

    Txt {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom; anchors.bottomMargin: (Config.barPosition === "bottom" && root.hasBar ? root.bandH + 26 : 0) + 14
        visible: root.home
        text: "Esc or Done: keep · Ctrl+Z: undo · Delete: remove the selected widget"
        color: Theme.fg; font.pixelSize: Theme.fontSmall
    }
}
