// Dock.qml — the dock: pinned apps + every running app, grouped by window class.
//
//   hover        icon grows (neighbours a little) and does a small hop
//   left click   not running -> launch (icon keeps hopping until a window shows up)
//                running      -> focus it; if already focused: next window / minimize
//   middle click new instance
//   right click  window list, new window, close all
//
// KWin exposes no wlr-foreign-toplevel, so windows come from kdotool (services/Windows.qml).
import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Services.SystemTray
import qs.config
import qs.services
import qs.components
import qs.modules.bar

PanelWindow {
    id: root
    required property var modelData
    screen: modelData

    readonly property var snowEdge: !shown || !screen ? null : ({
        x: frame.x + (vertical ? screen.width - width : 0), w: frame.width,
        y: screen.height - pushed - height + frame.y
    })
    readonly property int icon: Config.dockIconSize
    readonly property bool vertical: Config.dockStyle === "nextstep"
    readonly property int motionDuration: Config.motionDuration
    // What else stands on the bottom edge. The bar and a panel that keep windows out keep the dock's window out as well (the
    // compositor moves it up by `pushed`); one that does not is stepped over here, if it reaches the middle (`barOffset`).
    readonly property var below: DeskWidgets.userPanels.filter(p => p.edge === "bottom" && p.hide !== "autohide")
    readonly property int pushed: {
        if (root.vertical || !screen) return 0
        let n = Config.barPosition === "bottom" && DeskWidgets.barShown ? DeskWidgets.barKeeps : 0
        for (const p of below) if (p.reserve) { const a = DeskWidgets.panelAreas[p.id + "@" + screen.name]; if (a) n += a.h + 2 * a.gap }
        return n
    }
    readonly property int barOffset: {
        if (root.vertical || !screen) return 0
        const half = frame.width / 2 + 8, mid = screen.width / 2
        const bar = Config.barPosition === "bottom" && DeskWidgets.barShown && DeskWidgets.barKeeps === 0 ? Config.barHeight + Config.barMargin : 0
        return bar + Math.max(0, ...below.filter(p => !p.reserve).map(p => {
            const a = DeskWidgets.panelAreas[p.id + "@" + screen.name]
            return a && a.x < mid + half && a.x + a.w > mid - half ? a.h + a.gap : 0
        }))
    }
    readonly property int headroom: Math.ceil(icon * (Config.dockHoverScale - 1)) + Config.dockBounce * 2 + 30

    anchors { bottom: !root.vertical; top: root.vertical; left: !root.vertical; right: true }
    exclusionMode: ExclusionMode.Ignore
    exclusiveZone: !root.vertical && Config.dockVisibility === "always"
        ? (root.vertical ? frame.width + Config.barMargin : frame.height + Config.barMargin + root.barOffset) : 0
    implicitWidth: root.vertical ? frame.width + Config.barMargin + 12 : 0
    implicitHeight: root.vertical ? (screen ? screen.height : 1080) : frame.height + headroom + Config.barMargin + barOffset
    color: "transparent"
    // input region: the whole dock area down to the screen edge while shown, a thin strip while hidden
    mask: Region { item: root.fullscreenCovered ? emptyInput : root.shown ? hitArea : trigger }
    Item { id: emptyInput; width: 0; height: 0 }

    // ------------------------------------------------------------------ visibility (Plasma modes)
    // While hidden only a 3 px strip at the bottom edge takes input; touching it reveals the dock.
    readonly property string mode: root.vertical ? "cover" : Config.dockVisibility
    // Covering the complete output is enough to suppress edge activation.
    // Do not confuse a maximized window (which leaves room for panels) with it.
    readonly property bool fullscreenCovered: {
        if (Compositor.nativeSession) return Windows.nativeWindows.some(w => w.fullscreen && w.activated && w.screens.indexOf(root.screen) >= 0)
        const g = Windows.activeGeom
        if (mode === "always" || !g || !screen) return false
        return g.x <= screen.x + 1 && g.y <= screen.y + 1
            && g.x + g.w >= screen.x + screen.width - 1
            && g.y + g.h >= screen.y + screen.height - 1
    }
    onFullscreenCoveredChanged: {
        if (fullscreenCovered) {
            revealed = false
            menu.visible = false
            hoverIndex = -1
            hoverLabel = ""
            hideTimer.stop()
        }
    }

    // "dodge": does the focused (real, non-shell) window intersect the dock area on this screen?
    readonly property bool overlapped: {
        const g = Windows.activeGeom
        // Wayfire says where each window is: the dock steps aside only for one that really reaches it
        if (Compositor.wayfire && mode === "dodge" && Windows.wayfire && Windows.wayfire.known && screen) {
            const dw = frame.width + 24, dh = frame.height + Config.barMargin + barOffset + pushed
            return Windows.wayfire.covers(screen.name, (screen.width - dw) / 2, screen.height - dh, dw, dh)
        }
        if (Compositor.hyprland && mode === "dodge" && Windows.hypr && screen) {
            const dw = frame.width + 24, dh = frame.height + Config.barMargin + barOffset + pushed
            return Windows.hypr.covers(screen.x, screen.y, (screen.width - dw) / 2, screen.height - dh, dw, dh)
        }
        // labwc does not say where a window is: only a maximised or full-screen one in front is known to reach the dock
        if (Compositor.nativeSession && mode === "dodge")
            return Windows.nativeWindows.some(w => w.activated && !Windows.isMinimized(w) && (w.maximized || w.fullscreen) && w.screens.indexOf(root.screen) >= 0)
        if (mode !== "dodge" || !g || !screen) return false
        if (!Windows.windows.some(w => w.id === g.id)) return false   // desktop or shell surface focused
        const dw = root.vertical ? root.width : frame.width + 24
        const dh = root.vertical ? frame.height : frame.height + Config.barMargin + barOffset + pushed
        const dx = screen.x + (root.vertical ? screen.width - dw : (screen.width - dw) / 2)
        const dy = screen.y + (root.vertical ? frame.y : screen.height - dh)
        return g.x < dx + dw && g.x + g.w > dx && g.y < dy + dh && g.y + g.h > dy
    }
    readonly property bool autoHides: mode === "autohide" || (mode === "dodge" && overlapped)
    Binding { target: Windows.hypr; property: "watch"; value: true; when: Compositor.hyprland && root.mode === "dodge" && !!Windows.hypr }
    Binding { target: Windows; property: "watchGeometry"; value: root.mode !== "always"; when: root.mode !== "always" }

    property bool revealed: false
    readonly property bool shown: (!autoHides || revealed || DeskWidgets.editing) && (root.vertical || !Game.active) && !fullscreenCovered
    onShownChanged: Ui.dockShown = shown
    readonly property bool hovering: triggerHover.hovered || hitHover.hovered || frameHover.hovered
        || root.hoverIndex >= 0 || menu.visible || (Ui.popup !== "" && Ui.popupFrom === "dock")
    onHoveringChanged: {
        if (hovering && !fullscreenCovered) { hideTimer.stop(); revealed = true }
        else hideTimer.restart()
    }
    Timer { id: hideTimer; interval: Config.dockHideDelay; onTriggered: if (!root.hovering) root.revealed = false }

    Item {
        id: trigger
        x: root.vertical ? parent.width - width : 0
        y: root.vertical ? frame.y : parent.height - height
        width: root.vertical ? 3 : parent.width
        height: Game.active ? 0 : root.vertical ? frame.height : 3
        HoverHandler { id: triggerHover }
    }

    // covers the frame, the gap under it and the hover-label space above it,
    // so moving from the screen edge up onto the icons never leaves the input region
    Item {
        id: hitArea
        x: root.vertical ? 0 : (parent.width - width) / 2
        y: root.vertical ? frame.y : parent.height - height
        width: root.vertical ? parent.width : frame.width + 24
        height: frame.height + (root.vertical ? 0 : Config.barMargin + 34)
        HoverHandler { id: hitHover }
    }

    WlrLayershell.namespace: "dock"   // scope "dock": KWin's show desktop (Meta+D) leaves the dock visible
    WlrLayershell.layer: root.vertical || root.fullscreenCovered || Config.dockLayer === "bottom" ? WlrLayer.Bottom : WlrLayer.Top

    // ------------------------------------------------------------------ model
    function matchKeys(id, entry) {
        const keys = [id.toLowerCase(), id.split(".").pop().toLowerCase()]
        if (entry && entry.command && entry.command.length > 0)
            keys.push(String(entry.command[0]).split("/").pop().toLowerCase())
        return keys
    }

    // key -> { key, entry, pinned, windows: [{id, cls}] }
    readonly property var groupMap: {
        DesktopEntries.applications.values   // dependency: recompute once .desktop files are indexed
        const map = {}
        const used = {}
        const wins = Windows.dockWindows
        for (const id of Pins.current) {
            const entry = DesktopEntries.byId(id)
            if (!entry) continue
            const keys = matchKeys(id, entry)
            const ws = wins.filter(w => keys.indexOf(w.cls) >= 0)
            for (const w of ws) used[w.id] = true
            map[id] = { key: id, entry: entry, pinned: true, windows: ws }
        }
        for (const w of wins) {
            if (used[w.id]) continue
            if (!Config.dockRunning) continue
            if (!map[w.cls]) {
                const entry = DesktopEntries.byId(w.cls) || DesktopEntries.heuristicLookup(w.cls)
                map[w.cls] = { key: w.cls, entry: entry, pinned: false, windows: [] }
            }
            map[w.cls].windows.push(w)
        }
        return map
    }

    // Keep the Repeater backed by a ListModel updated in place so existing dock
    // icons are never destroyed and recreated when another app opens or closes.
    ListModel { id: keysModel }
    property var keys: []
    function syncKeys() {
        const pinned = Pins.current.filter(k => groupMap[k] !== undefined)
        const others = Object.keys(groupMap).filter(k => !groupMap[k].pinned)
        const next = pinned.concat(others)
        if (next.join("\n") === keys.join("\n")) return
        keys = next
        for (let i = keysModel.count - 1; i >= 0; i--) {
            if (next.indexOf(keysModel.get(i).key) < 0) keysModel.remove(i)
        }
        for (let i = 0; i < next.length; i++) {
            const k = next[i]
            let at = -1
            for (let j = i; j < keysModel.count; j++) {
                if (keysModel.get(j).key === k) { at = j; break }
            }
            if (at === i) continue
            if (at > i) keysModel.move(at, i, 1)
            else keysModel.insert(i, { key: k })
        }
    }
    onGroupMapChanged: syncKeys()
    Component.onCompleted: { syncKeys(); register() }
    readonly property int pinnedCount: keys.filter(k => groupMap[k] && groupMap[k].pinned).length

    // Icon lookup: a window class is not always a .desktop id, so try the obvious variants
    // before giving up — an unpinned app used to end up with no icon at all.
    function iconOf(name) {
        return Icons.resolve(name, "")
    }
    function iconFor(entry, cls) {
        return Icons.resolve(entry ? entry.icon : "", cls)
    }

    property int hoverIndex: -1
    signal hopped(int index)
    property string hoverLabel: ""
    property real hoverX: 0

    // ------------------------------------------------------------------ hover label
    Text {
        visible: !root.vertical && root.hoverLabel !== "" && !menu.visible && root.shown
        x: Math.max(0, Math.min(root.width - width, root.hoverX - width / 2))
        y: 2
        textFormat: Text.PlainText
        text: root.hoverLabel
        color: Theme.fg
        font.family: Theme.font
        font.pixelSize: Theme.fontSmall
        font.bold: true
        style: Text.Outline
        styleColor: Theme.bg
    }

    // ------------------------------------------------------------------ frame
    Box {
        id: frame
        x: root.vertical ? parent.width - width - Config.barMargin : (parent.width - width) / 2
        y: root.vertical ? Config.barHeight + Config.barMargin + 8 : parent.height - height - Config.barMargin - root.barOffset
        width: row.implicitWidth + (Config.dockStyle === "shelf" ? 14 : 20)
        height: root.vertical ? row.implicitHeight + 8 : root.icon + 22 + (Config.dockLabels ? Math.max(16, Theme.fontSmall + 4) : 0)
        color: Config.surfaceStyle === "glass" || Config.surfaceStyle === "hud" ? Theme.glassDock : Theme.bg
        brackets: Config.dockStyle === "floating" && Config.surfaceStyle === "hud"
        opacity: root.shown && !Ui.ghost ? 1 : 0

        transform: Translate {
            x: root.vertical && !root.shown ? frame.width + Config.barMargin + 12 : 0
            y: root.shown || root.vertical ? 0 : frame.height + Config.barMargin + root.barOffset + 6
            Behavior on x { NumberAnimation { duration: root.motionDuration } }
            Behavior on y { NumberAnimation { duration: root.motionDuration; easing.type: Config.motionStyle === "mechanical" ? Easing.Linear : Easing.OutCubic } }
        }
        Behavior on opacity { NumberAnimation { duration: Config.motionStyle === "none" ? 0 : Ui.ghost ? 1800 : root.motionDuration } }

        HoverHandler { id: frameHover }

        Behavior on width { NumberAnimation { duration: root.motionDuration; easing.type: Easing.OutCubic } }

        Grid {
            id: row
            anchors.centerIn: parent
            flow: root.vertical ? Grid.TopToBottom : Grid.LeftToRight
            rows: root.vertical ? Math.max(1, Math.floor(((root.screen ? root.screen.height : 1080) - Config.barHeight - 40) / (root.icon + 18))) : 1
            spacing: root.vertical ? 2 : Config.dockStyle === "shelf" ? 4 : 10

            // NEXTSTEP utility tiles (the bar's modules live here): clock, load, battery, Recycler
            Component {
                id: tileClock
                UtilityTile {
                    id: clockTile
                    size: root.icon
                    property date now: new Date()
                    Timer { interval: 1000; running: true; repeat: true; onTriggered: clockTile.now = new Date() }
                    Column {
                        anchors.centerIn: parent; spacing: 0
                        Text { anchors.horizontalCenter: parent.horizontalCenter; textFormat: Text.PlainText; text: Qt.formatDateTime(clockTile.now, "HH:mm")
                               color: Theme.fg; font.family: Theme.fontDisplay; font.pixelSize: Math.max(12, root.icon * 0.3); font.bold: true }
                        Text { anchors.horizontalCenter: parent.horizontalCenter; textFormat: Text.PlainText; text: Qt.formatDateTime(clockTile.now, "ddd d")
                               color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Math.max(9, root.icon * 0.2) }
                    }
                }
            }
            Component {
                id: tileLoad
                UtilityTile {
                    size: root.icon
                    onClicked: Ui.toggleAdmin()
                    Row {
                        anchors.centerIn: parent; spacing: 4
                        Repeater {
                            model: [SysMon.cpu, SysMon.mem, SysMon.disk]
                            Item {
                                required property real modelData
                                width: Math.max(6, root.icon * 0.16); height: root.icon * 0.62
                                Rectangle { anchors.fill: parent; color: "transparent"; border.width: 1; border.color: Theme.fg }
                                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                                            anchors.margins: 1; height: Math.max(0, (parent.height - 2) * Math.min(1, parent.modelData)); color: Theme.fg }
                            }
                        }
                    }
                }
            }
            Component {
                id: tileBattery
                UtilityTile {
                    size: root.icon
                    onClicked: Ui.togglePopup("battery", root.screen)
                    Column {
                        anchors.centerIn: parent; spacing: 3
                        Text { anchors.horizontalCenter: parent.horizontalCenter; textFormat: Text.PlainText; text: SysMon.batPct + "%"; color: Theme.fg
                               font.family: Theme.font; font.pixelSize: Math.max(11, root.icon * 0.26); font.bold: true }
                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: root.icon * 0.6; height: 7; color: "transparent"; border.width: 1; border.color: Theme.fg
                            Rectangle { x: 1; y: 1; height: parent.height - 2; width: (parent.width - 2) * Math.max(0, Math.min(1, SysMon.batPct / 100)); color: SysMon.batPct <= 15 ? Theme.critical : Theme.fg }
                        }
                    }
                }
            }
            Component {
                id: tileMail
                UtilityTile {
                    size: root.icon
                    onClicked: Quickshell.execDetached(["xdg-open", "mailto:"])
                    Canvas {                                        // an envelope: the frame and the flap, drawn on whole pixels
                        id: envelope
                        anchors.centerIn: parent
                        width: Math.round(root.icon * 0.56); height: Math.round(root.icon * 0.4)
                        onPaint: {
                            const ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.strokeStyle = Theme.fg; ctx.lineWidth = 2; ctx.lineJoin = "miter"
                            ctx.strokeRect(1, 1, width - 2, height - 2)
                            ctx.beginPath()
                            ctx.moveTo(1, 1); ctx.lineTo(width / 2, Math.round(height * 0.58)); ctx.lineTo(width - 1, 1)
                            ctx.stroke()
                        }
                        onWidthChanged: requestPaint()
                        onHeightChanged: requestPaint()
                        Component.onCompleted: requestPaint()
                        Connections { target: Theme; function onFgChanged() { envelope.requestPaint() } }
                    }
                }
            }
            Component {
                id: tileTray
                UtilityTile {
                    id: trayTile
                    size: root.icon
                    // the tray as a small grid: left click activates, right click opens the item's menu, middle is secondary
                    Grid {
                        anchors.centerIn: parent; columns: 2; spacing: 4
                        Repeater {
                            model: (SystemTray.items.values || []).slice(0, 4)
                            Item {
                                id: ti
                                required property var modelData
                                width: root.icon * 0.34; height: width
                                AppIcon { anchors.fill: parent; source: ti.modelData.icon; ink: Theme.fg; iconHint: ti.modelData.title || ti.modelData.id || "" }
                                MouseArea {
                                    id: trayIconMouse
                                    anchors.fill: parent; acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                                    hoverEnabled: true
                                    onContainsMouseChanged: Ui.middleHover(trayIconMouse, containsMouse, () => ti.modelData.secondaryActivate())
                                    onClicked: ev => {
                                        if (ev.button === Qt.MiddleButton) ti.modelData.secondaryActivate()
                                        else if (ev.button === Qt.RightButton && ti.modelData.hasMenu) { const q = ti.mapToItem(null, 0, ti.height); ti.modelData.display(root, q.x, q.y) }
                                        else ti.modelData.activate()
                                    }
                                }
                            }
                        }
                    }
                }
            }
            Component {
                id: tileTrash
                UtilityTile {
                    size: root.icon
                    onClicked: Icons.openFolder("trash:///")
                    Item {                                          // the Recycler: a bin drawn in the ink colour
                        anchors.centerIn: parent; width: root.icon * 0.46; height: root.icon * 0.52
                        Rectangle { x: -3; y: 0; width: parent.width + 6; height: 3; color: Theme.fg }
                        Rectangle { x: parent.width * 0.3; y: -3; width: parent.width * 0.4; height: 3; color: Theme.fg }
                        Rectangle { x: 1; y: 5; width: parent.width - 2; height: parent.height - 5; color: "transparent"; border.width: 2; border.color: Theme.fg }
                    }
                }
            }

            Repeater {
                id: slots
                model: keysModel

                Item {
                    id: slot
                    required property string key
                    required property int index
                    readonly property string modelData: key

                    readonly property var group: root.groupMap[modelData] || null
                    readonly property var entry: group ? group.entry : null
                    readonly property var wins: group ? group.windows : []
                    readonly property bool isRunning: wins.length > 0
                    readonly property bool isFocused: wins.some(w => w.id === Windows.activeId)
                    readonly property bool hovered: slotMouse.containsMouse
                    readonly property bool firstUnpinned: !root.vertical && group !== null && !group.pinned && index === root.pinnedCount && index > 0
                    property real lift: 0
                    property real hopHeight: Config.dockBounce
                    property int hopDelay: 0
                    property bool launching: false

                    width: (Config.dockLabels ? Math.max(root.icon, 64) : root.icon) + (firstUnpinned ? 16 : 0)
                    height: root.icon + 14 + (Config.dockLabels ? Math.max(16, Theme.fontSmall + 4) : 0)

                    function launch() {
                        if (!entry) return
                        AppStart.run(entry)
                        if (!isRunning) launching = true
                    }

                    onIsRunningChanged: if (isRunning) launching = false
                    onLaunchingChanged: if (!launching) settle.restart()
                    onHoveredChanged: {
                        if (hovered) {
                            root.hoverIndex = index
                            root.hoverLabel = (entry ? entry.name : modelData) + (wins.length > 1 ? "  [" + wins.length + "]" : "")
                            root.hoverX = mapToItem(null, width / 2 + (firstUnpinned ? 8 : 0), 0).x
                            if (!launching && Config.motionStyle === "fluid") { hopHeight = Config.dockBounce; hopDelay = 0; hop.restart() }
                            root.hopped(index)
                        } else if (root.hoverIndex === index) {
                            root.hoverIndex = -1
                            root.hoverLabel = ""
                        }
                    }

                    // separator between pinned and unpinned running apps
                    Rectangle {
                        visible: slot.firstUnpinned
                        x: 0
                        anchors.verticalCenter: parent.verticalCenter
                        width: 1
                        height: root.icon - 6
                        color: Theme.lineDim
                    }

                    Box {
                        visible: root.vertical || Config.dockStyle === "shelf"
                        x: appIcon.x - 2
                        y: 0
                        width: root.icon + 4
                        height: root.icon + 4
                        color: slot.hovered ? Theme.accent : Theme.bgRaised
                    }

                    AppIcon {
                        id: appIcon
                        ink: slot.hovered && (root.vertical || Config.dockStyle === "shelf") ? Theme.onAccent : Theme.fg
                        x: (slot.width - width + (slot.firstUnpinned ? 16 : 0)) / 2
                        y: 2
                        width: root.icon
                        height: root.icon
                        source: root.iconFor(slot.entry, slot.modelData)
                        fallbackText: slot.entry ? slot.entry.name : String(slot.modelData)
                        transformOrigin: Item.Bottom
                        // Magnification (PORCELAIN): a bell around the pointer, three icons each way, with a spring settle.
                        readonly property real bell: root.hoverIndex >= 0 && !root.vertical
                            ? Math.exp(-Math.pow(root.hoverIndex - slot.index, 2) / (2 * 1.1 * 1.1)) : 0
                        scale: Config.motionStyle === "none" || Config.motionStyle === "mechanical" ? 1
                            : Config.dockMagnify ? 1 + (Config.dockHoverScale - 1) * (Math.abs(root.hoverIndex - slot.index) <= 3 ? bell : 0)
                            : slot.hovered ? Config.dockHoverScale
                            : (root.hoverIndex >= 0 && Math.abs(root.hoverIndex - slot.index) === 1 ? 1 + (Config.dockHoverScale - 1) / 3 : 1)
                        Behavior on scale { NumberAnimation { duration: Config.dockMagnify ? 250 : root.motionDuration
                            easing.type: Config.dockMagnify ? Easing.OutBack : Easing.OutCubic; easing.overshoot: 1.1 } }
                        transform: Translate { y: slot.lift }
                    }

                    // app name under the icon (TUNER: dock labels)
                    Text {
                        visible: Config.dockLabels
                        anchors.horizontalCenter: appIcon.horizontalCenter
                        anchors.bottom: parent.bottom
                        width: slot.width - (slot.firstUnpinned ? 16 : 0) - 4
                        clip: true
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: slot.entry ? slot.entry.name : slot.modelData
                        color: slot.isFocused ? Theme.fg : Theme.fgDim
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                    }

                    // running indicator: one dot per window (max 3); the focused window's dot is amber
                    Row {
                        anchors.horizontalCenter: appIcon.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: Config.dockLabels ? 14 : 1
                        spacing: 3
                        Repeater {
                            model: Math.min(3, slot.wins.length)
                            Rectangle {
                                required property int index
                                readonly property bool focusedDot: slot.wins[index] && slot.wins[index].id === Windows.activeId
                                width: 4
                                height: 4
                                color: Config.liveGreen ? (focusedDot ? Theme.live : Qt.alpha(Theme.live, 0.55)) : focusedDot ? Theme.amber : Theme.fg
                            }
                        }
                    }

                    Connections {
                        target: root
                        function onHopped(i) {
                            if (Config.motionStyle !== "fluid" || Math.abs(i - slot.index) !== 1 || slot.launching || slot.hovered) return
                            slot.hopHeight = Config.dockBounce * 0.5
                            slot.hopDelay = 45
                            hop.restart()
                        }
                    }

                    SequentialAnimation {
                        id: hop
                        PauseAnimation { duration: slot.hopDelay }
                        NumberAnimation { target: slot; property: "lift"; to: -slot.hopHeight; duration: 110; easing.type: Easing.OutQuad }
                        NumberAnimation { target: slot; property: "lift"; to: 0; duration: 220; easing.type: Easing.InOutQuad }
                    }
                    SequentialAnimation {
                        running: slot.launching && Config.motionStyle === "fluid"
                        loops: Animation.Infinite
                        NumberAnimation { target: slot; property: "lift"; to: -Config.dockBounce * 2; duration: 300; easing.type: Easing.OutQuad }
                        NumberAnimation { target: slot; property: "lift"; to: 0; duration: 300; easing.type: Easing.InQuad }
                    }
                    NumberAnimation { id: settle; target: slot; property: "lift"; to: 0; duration: 150 }
                    Timer { running: slot.launching; interval: 8000; onTriggered: slot.launching = false }

                    MouseArea {
                        id: slotMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                        onContainsMouseChanged: Ui.middleHover(slotMouse, containsMouse, () => slot.launch())   // the compositor has the button
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ev => {
                            if (ev.button === Qt.MiddleButton) { slot.launch(); return }
                            if (ev.button === Qt.RightButton) { menu.openFor(slot); return }
                            if (!slot.isRunning) { slot.launch(); return }
                            const i = slot.wins.findIndex(w => w.id === Windows.activeId)
                            if (i < 0) Windows.activate(slot.wins[0].id)
                            else if (slot.wins.length > 1) Windows.activate(slot.wins[(i + 1) % slot.wins.length].id)
                            else Windows.minimize(slot.wins[i].id)
                        }
                    }
                }
            }
            // blocks of the bar's, brought here in the edit mode (Config.dockBlocks)
            Repeater {
                id: ownBlocks
                model: Config.dockBlocks
                Item {
                    id: own
                    required property var modelData
                    required property int index
                    readonly property alias block: ownBlock
                    width: Math.max(ownBlock.width, root.vertical ? root.icon + 4 : 1)
                    height: root.vertical ? ownBlock.height + 4 : root.icon + 14
                    PanelBlock {
                        id: ownBlock
                        x: (own.width - width) / 2
                        y: root.vertical ? 2 : 2 + (root.icon - height) / 2
                        kind: String(own.modelData)
                        host: root
                    }
                }
            }
            Loader { active: root.vertical && Config.dockTiles; sourceComponent: tileClock }
            Loader { active: root.vertical && Config.dockTiles; sourceComponent: tileLoad }
            Loader { active: root.vertical && Config.dockTiles && SysMon.batPct >= 0; sourceComponent: tileBattery }
            Loader { active: root.vertical && Config.dockTiles; sourceComponent: tileMail }
            Loader { active: root.vertical && Config.dockTiles && (SystemTray.items.values || []).length > 0; sourceComponent: tileTray }
            Loader { active: root.vertical && Config.dockTiles; sourceComponent: tileTrash }

        }
    }

    // ------------------------------------------------------------------ the blocks it holds, and Edit Desktop
    // what a block asks of the one that holds it (modules/bar/PanelBlock.qml)
    readonly property int cell: icon
    readonly property color ink: Theme.fg
    readonly property string edge: vertical ? "right" : "bottom"
    readonly property string popupEdge: edge
    readonly property Item frameItem: frame
    readonly property bool isDock: true                  // a popup of its own does not step over it (components/PopupPlacement.qml)
    readonly property var targetScreen: screen
    property var cells: ({})
    readonly property point corner: Qt.point(vertical && screen ? screen.width - width : 0, screen ? (vertical ? 0 : screen.height - pushed - height) : 0)
    function onScreen(item) { const at = item.mapToItem(null, 0, 0); return { x: corner.x + at.x, y: corner.y + at.y, w: item.width, h: item.height } }
    function pop(name) { Ui.togglePopup(name, root.screen, "dock") }
    function opened(name) { return Ui.popup === name && Ui.popupFrom === "dock" && Ui.targetScreen === root.screen }
    WlrLayershell.keyboardFocus: Ui.popup !== "" && Ui.popupFrom === "dock" && Ui.targetScreen === root.screen ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    PanelPopups { host: root; from: "dock"; names: Config.dockBlocks }
    // where it, its pinned applications and its blocks are, and a picture of one (modules/desktop/EditGrab.qml)
    function place() { return onScreen(frame) }
    function blockRects() {
        const out = []
        for (let i = 0; i < slots.count; i++) { const s = slots.itemAt(i); if (s && s.group && s.group.pinned) out.push(Object.assign({ name: "app:" + s.key, index: i }, onScreen(s))) }
        for (let i = 0; i < ownBlocks.count; i++) { const b = ownBlocks.itemAt(i); if (b && b.block.width > 0) out.push(Object.assign({ name: b.block.kind, index: i }, onScreen(b))) }
        return out
    }
    function picture(name, done, index) { const i = name === "" ? frame : name.startsWith("app:") ? slots.itemAt(index) : ownBlocks.itemAt(index); return !!i && i.grabToImage(done) }
    property string heldAs: ""
    function register() { DeskWidgets.unhold(heldAs, root); heldAs = screen ? "dock@" + screen.name : ""; DeskWidgets.hold(heldAs, root) }
    onScreenChanged: register()
    Component.onDestruction: DeskWidgets.unhold(heldAs, root)

    // ------------------------------------------------------------------ context menu
    PopupWindow {
        id: menu
        property var slotItem: null
        readonly property var group: slotItem ? slotItem.group : null

        function openFor(s) {
            slotItem = s
            Windows.fetchTitles(s.wins.map(w => w.id))
            visible = true
        }

        anchor.item: slotItem
        anchor.edges: root.vertical ? Edges.Left : Edges.Top
        anchor.gravity: root.vertical ? Edges.Left : Edges.Top
        anchor.margins.bottom: 12
        implicitWidth: 300
        implicitHeight: menuCol.implicitHeight + 2 * Theme.pad
        grabFocus: true
        visible: false
        color: "transparent"

        Box {
            anchors.fill: parent
            brackets: true

            Column {
                id: menuCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.pad
                spacing: 4

                Txt {
                    width: parent.width
                    text: menu.group ? "[ " + ((menu.group.entry ? menu.group.entry.name : menu.group.key).toUpperCase()) + " ]" : ""
                    color: Theme.fgDim
                    font.pixelSize: Theme.fontSmall
                    font.bold: true
                    elide: Text.ElideRight
                }

                Repeater {
                    model: menu.group ? menu.group.windows : []
                    Rectangle {
                        id: winRow
                        required property var modelData
                        readonly property bool isActive: modelData.id === Windows.activeId
                        width: menuCol.width
                        height: 24
                        color: winMouse.containsMouse ? Theme.accent : "transparent"

                        Txt {
                            anchors.left: parent.left
                            anchors.leftMargin: 6
                            anchors.right: closeGlyph.left
                            anchors.verticalCenter: parent.verticalCenter
                            text: (winRow.isActive ? "> " : "  ") + (Windows.titles[winRow.modelData.id] || winRow.modelData.cls)
                            color: winMouse.containsMouse ? Theme.onAccent : Theme.fg
                            font.pixelSize: Theme.fontSmall
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: winMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: { Windows.activate(winRow.modelData.id); menu.visible = false }
                        }
                        Txt {
                            id: closeGlyph
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            text: Theme.gClose
                            color: winMouse.containsMouse ? Theme.onAccent : Theme.fgDim
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -4
                                onClicked: Windows.closeWindow(winRow.modelData.id)
                            }
                        }
                    }
                }

                Separator { vertical: false; width: menuCol.width; visible: menu.group !== null && menu.group.windows.length > 0 }

                Flow {
                    width: menuCol.width
                    spacing: 6
                    Btn {
                        readonly property string pinKey: menu.group && menu.group.entry ? (menu.group.entry.id || menu.group.key) : ""
                        label: Pins.has(pinKey) ? "UNPIN" : Pins.perWorkspace ? "PIN ON THIS WORKSPACE" : "PIN"
                        visible: pinKey !== ""
                        onClicked: { Pins.toggle(pinKey); menu.visible = false }
                    }
                    Btn {
                        label: "SHARED PINS"
                        visible: Pins.own
                        onClicked: { Pins.shareAgain(); menu.visible = false }
                    }
                    Btn {
                        label: "NEW WINDOW"
                        visible: menu.group !== null && menu.group.entry !== null
                        onClicked: { menu.slotItem.launch(); menu.visible = false }
                    }
                    Btn {
                        label: "CLOSE ALL"
                        danger: true
                        confirm: true
                        visible: menu.group !== null && menu.group.windows.length > 0
                        onClicked: {
                            for (const w of menu.group.windows) Windows.closeWindow(w.id)
                            menu.visible = false
                        }
                    }
                }

                Txt {
                    visible: !Windows.available && !Compositor.nativeSession       // kdotool is KWin's window list
                    width: menuCol.width
                    text: "kdotool is not installed — running apps unavailable"
                    color: Theme.critical
                    font.pixelSize: 10
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
