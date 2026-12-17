// Bar.qml — floating top bar (mirrors your Plasma panel: 8 px from the edges,
// dark background, 1 px light frame). Basic system controls live here as
// dropdowns: network, bluetooth, audio, clipboard, capture, night light, calendar.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: bar
    required property var modelData
    screen: modelData

    readonly property bool workstation: integrated && (Config.barStyle === "attache" || (Config.surfaceStyle === "slab" && Config.bevelDepth >= 2))
    readonly property int mediaTitleWidth: bar.workstation ? Math.min(300, Math.max(60, Math.floor(frame.width * 0.22) - 80)) : 300
    readonly property bool integrated: Config.desktopLayout === "panel" || Config.desktopLayout === "bottom-panel"
    readonly property bool atBottom: Config.barPosition === "bottom"
    anchors { top: !bar.atBottom; bottom: bar.atBottom; left: true; right: true }
    // as pieces the bar floats off every edge of the screen, however close the preset holds its bar
    readonly property int inset: bar.pieces ? Math.max(Config.barInset, 8) : Config.barInset
    margins {
        top: bar.inset
        bottom: bar.inset
        left: bar.inset
        right: bar.inset
    }
    // AERO taskbar: real glass (compositor blur behind a tinted GlassSurface) and a start orb that
    // rises above the bar's top edge. Axes decide this, not the preset name.
    readonly property int shade: Theme.shadow       // room for the frame's shadow
    readonly property bool glass: Theme.aeroBar && integrated
    readonly property bool hasOrb: glass && Config.aeroStartOrb && Config.barHas("launcher")
    readonly property int orbOverhang: hasOrb ? 7 : 0
    // A floating tonal panel (STANDARD) keeps its soft shadow on every side and the same gap all round: room for the shadow
    // above it as well, the frame inset equally left and right, and input only where the frame is.
    readonly property bool soft: Theme.tonal && Config.barInset > 0
    readonly property int halo: soft ? Theme.shadow : 0
    implicitHeight: Config.barHeight + bar.shade + orbOverhang + halo
    exclusiveZone: Config.barHeight + bar.shade + (bar.atBottom ? 0 : bar.halo)
    // what the bar keeps for itself from its edge, for the outlines of panels of your own (modules/bar/UserPanel.qml)
    readonly property int keeps: exclusiveZone + (atBottom ? margins.bottom : margins.top)
    onKeepsChanged: DeskWidgets.barKeeps = keeps
    Component.onCompleted: DeskWidgets.barKeeps = keeps
    color: "transparent"
    BackgroundEffect.blurRegion: bar.glass ? aeroGlass.blurRegion : Config.frost > 0 && !bar.pieces ? frostRegion : null
    // POLAR LIGHT: the bar is frosted (the compositor blurs what lies behind the strip)
    Region { id: frostRegion; item: frame; radius: frame.radius }
    mask: bar.pieces ? piecesMask : bar.orbOverhang > 0 ? aeroMask : bar.soft ? softMask : null
    // as pieces only the pieces take the pointer: a click between two of them is a click on the desktop
    Variants {
        id: pieceRegions
        model: bar.pieceRects
        Region {
            required property var modelData
            x: frame.x + Math.round(modelData.x0) - 6
            y: frame.y
            width: Math.round(modelData.x1 - modelData.x0) + 12
            height: frame.height
        }
    }
    Region { id: piecesMask; regions: pieceRegions.instances }
    Region { id: softMask; item: frame }
    Region {
        id: aeroMask
        item: frame
        Region { item: orbHost }
    }

    WlrLayershell.namespace: "dock"   // scope "dock": KWin's show desktop (Meta+D) leaves the bar visible
    WlrLayershell.layer: WlrLayer.Top

    IdleInhibitor { window: bar; enabled: Compositor.nativeSession && SleepLock.active }

    // Glyphs for the system modules: "nerd" puts one before each value; "icons" lets the glyph carry the state and keeps a
    // number only where it is news (the battery), so the eye reads the row at a glance instead of reading it.
    readonly property bool glyphs: Config.barLabelStyle === "nerd" || Config.barLabelStyle === "icons"
    readonly property bool iconsOnly: Config.barLabelStyle === "icons"
    function netGlyph() {
        if (!Net.online) return Net.type === "ethernet" ? Theme.g(0xF0202) : Theme.g(0xF092E)
        if (Net.type === "ethernet") return Theme.g(0xF0200)
        const here = (Net.networks || []).find(n => n.active)
        const q = here ? Number(here.signal) : 75
        return Theme.g(q >= 75 ? 0xF0928 : q >= 50 ? 0xF0925 : q >= 25 ? 0xF0922 : 0xF091F)
    }
    function volGlyph() {
        if (Audio.muted || Audio.volume <= 0) return Theme.g(0xF0581)
        return Theme.g(Audio.volume < 0.34 ? 0xF057F : Audio.volume < 0.67 ? 0xF0580 : 0xF057E)
    }
    function btGlyph() { return !Bt.enabled ? Theme.g(0xF00B2) : Bt.connected.length > 0 ? Theme.g(0xF00B1) : Theme.g(0xF00AF) }
    function batGlyph() {
        if (SysMon.batStatus === "Charging") return Theme.gBatteryCharging
        const p = SysMon.batPct
        return p >= 95 ? Theme.gBattery : p <= 15 ? Theme.g(0xF0083) : Theme.g(0xF007A + Math.max(0, Math.min(8, Math.floor(p / 10) - 1)))
    }

    function target() { Ui.targetScreen = bar.screen }
    function pop(name) { Ui.togglePopup(name, bar.screen) }
    readonly property var snowEdge: ({
        x: Config.barInset + frame.x, w: frame.width,
        y: (atBottom && screen ? screen.height - height - Config.barInset : Config.barInset) + frame.y
    })
    readonly property Item frameItem: frame        // the bar as it is drawn (its window is larger: shadow, overhang)
    // what the calendar hangs from: the clock that is shown
    readonly property Item calendarAnchor: Config.barCenterClock ? centreClock : clock
    Connections {
        target: Ui
        function onAnchorAsked(name) {
            if (name !== "calendar" || bar.screen !== (Ui.targetScreen || Quickshell.screens[0])) return
            const at = bar.calendarAnchor.mapToItem(null, 0, 0)
            Ui.popupAnchor = { name: name, x: at.x, y: at.y, w: bar.calendarAnchor.width, h: bar.calendarAnchor.height,
                               screen: bar.screen ? bar.screen.name : "", barWidth: bar.width, barHeight: bar.height, position: Config.barPosition,
                               frameY: frame.y, frameHeight: frame.height }
        }
    }
    readonly property bool here: Ui.targetScreen === bar.screen
    // the order of the groups (Config.barOrder): unknown names dropped, a group left out keeps its default place
    readonly property var order: {
        const want = (Array.isArray(Config.barOrder) ? Config.barOrder : []).filter((g, i, all) => Config.barGroups.indexOf(g) >= 0 && all.indexOf(g) === i)
        const out = want.slice()
        Config.barGroups.forEach((g, i) => { if (out.indexOf(g) < 0) out.splice(Math.min(i, out.length), 0, g) })
        return out
    }
    // the separators between the groups know their neighbours only in the default order; another order goes without them
    // the groups as the bar shows them now, for tests (shell.qml, desk barGroups)
    function groupsShown() { return Array.from(row.children).filter(c => !c.gapItem).map(c => c.grp).filter((g, i, all) => g && all[i - 1] !== g) }
    // Islands (Config.barIslands): the bar is no strip at all but floating pieces, one per group, each a panel of its own
    // with gaps between, as Plasma's floating panels. The glass bar (CIRRUS) keeps its tinted islands on the one pane.
    readonly property bool pieces: Config.barIslands && !bar.glass
    // where each piece stands in the frame: the visible items of one group, side by side (row arrange() keeps them so).
    // An item that fills the room it is given (the task strip, the centre's spacer) counts only as wide as what it holds.
    readonly property var pieceRects: {
        if (!pieces) return []
        const out = []
        let cur = null
        for (const c of row.children) {
            if (!c.grp || c.grp === "end" || c.gapItem || !c.visible || c.width <= 0) continue
            const held = c.contentWidth !== undefined ? c.contentWidth : c.implicitWidth       // the task strip says what it holds
            if (held <= 0) continue
            const w = c.width > held + 40 ? held : c.width
            const x0 = row.x + c.x * row.scale, x1 = row.x + (c.x + w) * row.scale
            if (cur && cur.g === c.grp) cur.x1 = x1
            else { cur = { g: c.grp, x0: x0, x1: x1 }; out.push(cur) }
        }
        return out
    }
    readonly property bool defaultOrder: JSON.stringify(order) === JSON.stringify(Config.barGroups)
    readonly property bool trayVisible: Config.barHas("tray") && tray.all.length > 0
    readonly property bool loadVisible: Config.barHas("cpu") || Config.barHas("mem")
        || (SysMon.gpu >= 0 && Config.barHas("gpu")) || (SysMon.temp > 0 && Config.barHas("temp"))
    readonly property bool transientVisible: (!!Timers.soonest && Config.barHas("timer"))
        || (Downloads.runningCount > 0 && Config.barHas("downloads"))
        || (Game.active && Config.barHas("game")) || (Rec.active && Config.barHas("rec"))
        || (SleepLock.active && Config.barHas("awake"))
    readonly property bool controlsVisible: Config.barHas("net") || (Bt.available && Config.barHas("bt"))
        || Config.barHas("vol") || (Audio.micReady && Audio.micMuted && Config.barHas("mic"))
        || (SysMon.batPct >= 0 && Config.barHas("bat")) || (Kbd.current !== "" && Config.barHas("kbd"))
    readonly property bool actionsVisible: Config.barHas("clip") || Config.barHas("shot") || Config.barHas("nite")
    readonly property bool tailVisible: Config.barHas("panels") || Config.barHas("admin")
        || Config.barHas("control") || (Config.barHas("clock") && !Config.barCenterClock) || Config.barHas("session")
    readonly property bool afterLauncherVisible: Config.barHas("workspaces") || Config.barHas("overview")
        || ticker.visible || integrated || loadVisible || transientVisible || controlsVisible
        || actionsVisible || bar.trayVisible || tailVisible

    Box {
        id: frame
        anchors.fill: parent
        anchors.rightMargin: Theme.shadow
        anchors.leftMargin: bar.soft ? Theme.shadow : 0
        anchors.bottomMargin: Theme.shadow
        anchors.topMargin: bar.orbOverhang + bar.halo
        glassChrome: true
        ceremonial: Config.checkerTrim
        shadowEnabled: !bar.glass && !bar.pieces     // glass casts no hard offset block
        bare: bar.glass || bar.pieces
        border.width: bar.pieces ? 0 : Config.surfaceStyle === "flat" ? (Config.flatBorders ? Theme.border : 0) : Config.surfaceStyle === "bevel" ? Math.max(2, Theme.border) : Theme.border
        color: bar.glass || Ui.ghost || bar.pieces ? "transparent" : Theme.aeroBar ? Qt.alpha("#263e55", Config.aeroGloss * 0.2 + 0.8) : Theme.glassBar
        border.color: Ui.ghost ? Theme.lineDim : Theme.line
        brackets: !bar.integrated && Config.barStyle === "hud" && !bar.pieces
        radius: Theme.tonal && Config.barInset > 0 ? Theme.radius + 4
            : bar.integrated || Config.barStyle === "taskbar" || Config.barStyle === "frontpanel" || Config.barStyle === "workbench"
            ? 0 : Theme.radius
        Behavior on color { ColorAnimation { duration: Ui.ghost ? 1800 : 150 } }
        Behavior on border.color { ColorAnimation { duration: Ui.ghost ? 1800 : 150 } }

        GlassSurface {
            id: aeroGlass
            anchors.fill: parent
            visible: bar.glass
            opacity: Ui.ghost ? 0 : 1
            radius: 0
            tint: Qt.darker(Config.glassTint, 1.7)
            tintAlpha: 0.6
        }
        // the sheen of the glass: a lighter upper half that ends in a line, as light lies on a thick pane
        Rectangle {
            visible: bar.glass && !Ui.ghost
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            height: Math.round(parent.height * 0.48)
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.alpha("white", 0.30) }
                GradientStop { position: 1; color: Qt.alpha("white", 0.07) }
            }
        }
        Rectangle { visible: bar.glass && !Ui.ghost; anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Qt.alpha("white", 0.65) }

        // a status line in the accent colour on the edge that faces the desktop (STANDARD's mission console)
        Rectangle {
            visible: Config.barRule && !Ui.ghost && !bar.pieces      // across the gaps between pieces it would float on nothing
            z: 11
            anchors.left: parent.left; anchors.right: parent.right
            anchors.leftMargin: frame.radius; anchors.rightMargin: frame.radius
            y: bar.atBottom ? 0 : parent.height - height
            height: 2
            color: Theme.accent
        }
        // a ribbed grille in the middle of the bar (PORCELAIN's ceramic appliance)
        Row {
            visible: Config.ribs && !Config.barCenterClock && !Ui.ghost
            anchors.centerIn: parent
            spacing: 3
            Repeater {
                model: 9
                Rectangle { width: 2; height: Math.round(frame.height * 0.42); radius: 1; color: Theme.lineDim }
            }
        }

        // the hour centred between two sunburst fans (MIDNIGHT) or pocket-watch ornaments (WONDERLAND)
        Row {
            visible: Config.barCenterClock && Config.barHas("clock")
            anchors.centerIn: parent
            spacing: 10
            Ornament { kind: Config.checkerTrim ? "wonderland" : "sunburst"; visible: Config.barClockOrnaments; anchors.verticalCenter: parent.verticalCenter; gold: Config.checkerTrim ? Theme.amber : Theme.line }
            Clock {
                id: centreClock
                availableHeight: frame.height
                active: Ui.popup === "calendar" && bar.here
                onClicked: bar.pop("calendar")
            }
            Ornament { kind: Config.checkerTrim ? "wonderland" : "sunburst"; visible: Config.barClockOrnaments; anchors.verticalCenter: parent.verticalCenter; gold: Config.checkerTrim ? Theme.amber : Theme.line; mirror: true }
        }
        // the floating pieces, under the row they hold
        Repeater {
            model: bar.pieceRects
            Box {
                required property var modelData
                // a colour of its own for this group's island (Config.barIslandTints, REDLINE): its edge, and a faint wash of it
                readonly property string tint: (Config.barIslandTints || {})[modelData.g] || ""
                x: Math.round(modelData.x0) - 6
                width: Math.round(modelData.x1 - modelData.x0) + 12
                y: 0
                height: frame.height
                color: Ui.ghost ? "transparent" : tint !== "" ? Qt.tint(Theme.glassBar, Qt.alpha(tint, 0.2)) : Theme.glassBar
                border.color: Ui.ghost ? Theme.lineDim : tint !== "" ? tint : Theme.line
                radius: Theme.tonal ? Theme.radius + 4 : Theme.radius
                brackets: Config.barStyle === "hud" && !Theme.tonal
                glassChrome: true
            }
        }
        RowLayout {
            id: row
            // the groups in Config.barOrder (ROADMAP Open work 7.2): each child names its group (grp); arrange() puts them in order
            property var original: []
            // with islands as pieces, a gap stands between two groups (made once, kept for each place between groups)
            property var gaps: []
            function gap(i) {
                while (gaps.length <= i) {
                    const o = Qt.createQmlObject('import QtQuick; import QtQuick.Layouts; Item { property bool gapItem: true; property bool on: false; visible: on; implicitWidth: 0; Layout.preferredWidth: 14; Layout.fillHeight: true }', row)
                    o.on = Qt.binding(() => bar.pieces)
                    gaps = gaps.concat([o])
                }
                return gaps[i]
            }
            function arrange() {
                if (!original.length) original = Array.from(children).filter(c => !c.gapItem)
                const groups = bar.order.concat(["end"])
                groups.forEach((g, i) => {
                    if (i > 0) { const s = gap(i - 1); s.parent = null; s.parent = row }
                    for (const item of original) if (item.grp === g) { item.parent = null; item.parent = row }
                })
            }
            Component.onCompleted: arrange()
            Connections { target: bar; function onOrderChanged() { row.arrange() } }
            opacity: Ui.ghost ? 0 : 1
            Behavior on opacity { NumberAnimation { duration: Ui.ghost ? 1800 : 150; easing.type: Easing.InOutQuad } }
            // Reserve enough room to scroll tasks even when the tray grows. The
            // preferred width is independent of the allocated width, so resizing
            // never feeds back into the decision to shrink the controls.
            readonly property real available: Math.max(1, frame.width - 12)
            x: 6
            anchors.verticalCenter: parent.verticalCenter
            transformOrigin: Item.Left
            width: bar.workstation ? Math.max(available, implicitWidth) : available
            height: parent.height
            scale: available / width
            spacing: 2

            // ---------------- left
            Item {
                property string grp: "launcher"
                id: orbHost
                visible: bar.hasOrb
                Layout.preferredWidth: orb.width
                Layout.fillHeight: true
                Orb {
                    id: orb
                    anchors.bottom: parent.bottom
                    height: Config.barHeight + bar.orbOverhang
                    width: height
                    hot: Ui.launcher && Ui.launcherPrefix === ""
                    onClicked: { bar.target(); Ui.toggleLauncher() }
                    picture: Quickshell.shellPath("assets/app-icons/zoria-glass.png")      // the glass tile with the hare (the user's)
                    // the shell's own mark in the orb (the hare, white on the glass), not a grid of dots
                    emblem: Image {
                        anchors.centerIn: parent
                        width: Math.round(orb.height * 0.62); height: width
                        source: Quickshell.shellPath("assets/app-icons/revish-mark.svg")
                        sourceSize.width: width * 2; sourceSize.height: height * 2
                        smooth: true
                    }
                }
            }
            BarButton {
                property string grp: "launcher"
                visible: Config.barHas("launcher") && !bar.hasOrb
                glyph: Theme.gApps
                dot: Config.launcherDot
                text: Config.launcherLabel
                orb: bar.integrated && Config.surfaceStyle === "glass" && Config.aeroStartOrb
                prominent: true
                active: Ui.launcher && Ui.launcherPrefix === ""
                onClicked: { bar.target(); Ui.toggleLauncher() }
            }
            // PORCELAIN menu bar: the focused app's name in semibold (PRESETS 7.8)
            Text {
                property string grp: "launcher"
                id: appName
                visible: Config.barAppName && text !== ""
                Layout.leftMargin: 6; Layout.rightMargin: 8
                readonly property var win: Compositor.nativeSession ? Windows.activeId : null
                readonly property var entry: win && win.appId ? (DesktopEntries.byId(win.appId) || DesktopEntries.heuristicLookup(win.appId)) : null
                text: win && win.appId ? String(entry ? entry.name : win.appId) : ""
                color: Theme.barInk
                font.family: Theme.font; font.pixelSize: Theme.fontNormal; font.weight: Font.DemiBold
                elide: Text.ElideRight
                Layout.maximumWidth: 220
            }
            Separator { property string grp: "launcher"; Layout.preferredHeight: 22; visible: bar.defaultOrder && (!Config.barIslands && Config.barHas("launcher") && bar.afterLauncherVisible && !bar.hasOrb) }
            Island {
                property string grp: "workspaces"
                tinted: !bar.pieces
                shown: Config.barHas("workspaces")
                Workspaces { Layout.fillHeight: true; Layout.leftMargin: 4; Layout.rightMargin: 4 }
            }
            BarButton {
                property string grp: "workspaces"
                visible: Config.barHas("overview")
                glyph: Theme.gOverview
                onClicked: KWin.overview()
            }
            Separator { property string grp: "media"; Layout.preferredHeight: 22; visible: bar.defaultOrder && (ticker.visible) }
            MediaTicker {
                property string grp: "media"
                id: ticker
                titleLimit: bar.mediaTitleWidth
                visible: Config.mediaPosition === "left" && Media.hasPlayer && Media.label !== "" && Config.barHas("media")
                onClicked: { bar.target(); Ui.toggleMedia() }
            }

            TaskStrip {
                property string grp: "tasks"
                adaptive: bar.workstation
                Layout.preferredWidth: adaptive ? Math.min(taskCount, 3) * (minimumTile + gap) : 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: bar.integrated || Config.panelTasks
                showPins: bar.integrated || Config.panelTaskPins
            }

            Item {
                property string grp: "tasks"
                Layout.fillWidth: !bar.integrated
                Layout.preferredWidth: centerTicker.visible ? centerTicker.implicitWidth : 0
                Layout.fillHeight: true
                MediaTicker {
                    id: centerTicker
                    titleLimit: bar.mediaTitleWidth
                    anchors.centerIn: parent
                    visible: Config.mediaPosition === "center" && Media.hasPlayer && Media.label !== "" && Config.barHas("media")
                    onClicked: { bar.target(); Ui.toggleMedia() }
                }
            }
            MediaTicker {
                property string grp: "tasks"
                id: rightTicker
                titleLimit: bar.mediaTitleWidth
                visible: Config.mediaPosition === "right" && Media.hasPlayer && Media.label !== "" && Config.barHas("media")
                onClicked: { bar.target(); Ui.toggleMedia() }
            }

            // ---------------- critical warnings (services/Alerts.qml): only while one holds
            AlertChip { property string grp: "tasks" }

            // ---------------- retro workstation status LED bezel window (ATTACHE)
            Rectangle {
                property string grp: "tasks"
                id: ledBezel
                visible: Config.statusLeds
                Layout.preferredHeight: Math.max(Theme.px(24), Config.barHeight - 10)
                Layout.preferredWidth: ledRow.implicitWidth + 14
                Layout.alignment: Qt.AlignVCenter
                color: "#090a0b"
                border.width: 1
                border.color: Theme.bevelDark
                Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right; height: 1; color: Theme.bevelLight }
                Rectangle { anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.right: parent.right; width: 1; color: Theme.bevelLight }
                Row {
                    id: ledRow
                    anchors.centerIn: parent
                    spacing: 8
                    Repeater {
                        model: [
                            { tag: "POWER", on: true, col: "#2ee66b" },
                            { tag: "ACT", on: SysMon.cpu > 0.08, col: SysMon.cpu > 0.8 ? "#ffb020" : "#2ee66b" },
                            { tag: "NET", on: Net.online, col: "#2ee66b" },
                            { tag: "BAT", on: SysMon.batPct >= 0, col: SysMon.batStatus === "Charging" ? "#ffb020" : SysMon.batPct >= 0 && SysMon.batPct <= 15 ? "#e0382f" : "#2ee66b" }
                        ]
                        Column {
                            required property var modelData
                            visible: modelData.tag !== "BAT" || SysMon.batPct >= 0
                            spacing: 2
                            anchors.verticalCenter: parent.verticalCenter
                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: Theme.px(10); height: Theme.px(4); radius: 1
                                color: modelData.on ? modelData.col : "#1a221d"
                                border.width: 1
                                border.color: modelData.on ? Qt.lighter(modelData.col, 1.35) : "#111513"
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: modelData.tag
                                font.family: Theme.terminalFont
                                font.pixelSize: Math.max(7, Theme.px(8))
                                font.bold: true
                                color: modelData.on ? "#b8c0b8" : "#565c58"
                            }
                        }
                    }
                }
            }

            // ---------------- system load
            Chip {
                property string grp: "load"
                visible: Config.barHas("cpu")
                label: "CPU"
                glyph: bar.glyphs ? Theme.gCpu : ""
                value: Math.round(SysMon.cpu * 100) + "%"
                alert: SysMon.cpu > 0.9
                interactive: true
                onClicked: { bar.target(); Ui.toggleAdmin() }
            }
            Chip {
                property string grp: "load"
                visible: Config.barHas("mem")
                label: "MEM"
                glyph: bar.glyphs ? Theme.gMemory : ""
                value: Math.round(SysMon.mem * 100) + "%"
                alert: SysMon.mem > 0.9
                interactive: true
                onClicked: { bar.target(); Ui.toggleAdmin() }
            }
            Chip {
                property string grp: "load"
                visible: SysMon.gpu >= 0 && Config.barHas("gpu")
                label: "GPU"
                glyph: bar.glyphs ? Theme.gGpu : ""
                value: Math.round(SysMon.gpu * 100) + "%"
                alert: SysMon.gpu > 0.95
                interactive: true
                onClicked: { bar.target(); Ui.toggleAdmin() }
            }
            Chip {
                property string grp: "load"
                visible: SysMon.temp > 0 && Config.barHas("temp")
                label: "TMP"
                glyph: bar.glyphs ? Theme.gTemp : ""
                value: Math.round(SysMon.temp) + "°"
                alert: SysMon.temp > 90
            }
            Separator { property string grp: "load"; Layout.preferredHeight: 22; visible: bar.defaultOrder && (bar.loadVisible && (bar.transientVisible || bar.controlsVisible || bar.actionsVisible || bar.trayVisible || bar.tailVisible)) }

            // ---------------- running countdown / downloads (click opens the panel)
            Chip {
                property string grp: "transient"
                visible: !!Timers.soonest && Config.barHas("timer")
                label: "TMR"
                glyph: bar.glyphs ? Theme.gTimer : ""
                value: Timers.soonest ? Timers.fmt(Timers.remaining(Timers.soonest)) + (Timers.running.length > 1 ? " +" + (Timers.running.length - 1) : "") : ""
                interactive: true
                onClicked: { bar.target(); Panels.setOpen("timer", true) }
            }
            Chip {
                property string grp: "transient"
                visible: Downloads.runningCount > 0 && Config.barHas("downloads")
                label: "DL"
                glyph: bar.glyphs ? Theme.gDownload : ""
                value: Downloads.runningCount + (Downloads.queuedCount ? "+" + Downloads.queuedCount : "")
                interactive: true
                onClicked: { bar.target(); Panels.setOpen("dl", true) }
            }

            // ---------------- game mode, only while on (click to leave)
            Chip {
                property string grp: "transient"
                visible: Game.active && Config.barHas("game")
                label: "GAME"
                glyph: bar.glyphs ? Theme.gGamepad : ""
                value: "on"
                interactive: true
                onClicked: Game.setActive(false)
            }

            // ---------------- screen recording, only while it runs (click to stop)
            Chip {
                property string grp: "transient"
                visible: Rec.active && Config.barHas("rec")
                label: "REC"
                glyph: bar.glyphs ? Theme.gRecord : ""
                value: Rec.fmt(Rec.elapsed)
                alert: true
                interactive: true
                onClicked: Rec.stop()
            }

            // ---------------- sleep lock, only while on (click to turn off)
            Chip {
                property string grp: "transient"
                visible: SleepLock.active && Config.barHas("awake")
                label: "AWAKE"
                glyph: bar.glyphs ? Theme.gAwake : ""
                value: "on"
                interactive: true
                onClicked: SleepLock.setActive(false)
            }

            // ---------------- the state of the machine and the tray: one island under the tonal language
            Island {
                property string grp: "status"
                tinted: !bar.pieces
                shown: bar.controlsVisible || bar.actionsVisible || bar.trayVisible
                // ---------------- basic controls (dropdowns)
                Chip {
                    id: netChip
                    visible: Config.barHas("net")
                    // Never expose NetworkManager's arbitrary profile name here
                    // (for example "Wired connection 1").  The bar only reports
                    // the transport currently in use.
                    label: Net.type === "ethernet" ? "Eth" : "Wi-Fi"
                    glyph: bar.iconsOnly ? bar.netGlyph() : bar.glyphs ? Theme.gNetwork : ""
                    value: bar.iconsOnly ? "" : Config.barLabelStyle === "nerd"
                        ? (Net.type === "ethernet" ? "Eth" : "Wi-Fi") : ""
                    alert: !Net.online
                    interactive: true
                    active: Ui.popup === "net" && bar.here
                    onClicked: bar.pop("net")
                }
                Chip {
                    id: btChip
                    visible: Bt.available && Config.barHas("bt")
                    label: "BT"
                    glyph: bar.iconsOnly ? bar.btGlyph() : bar.glyphs ? Theme.gBluetooth : ""
                    value: bar.iconsOnly ? "" : !Bt.enabled ? "off" : (Bt.connected.length > 0 ? (Bt.connected.length === 1 ? Bt.connected[0].name : Bt.connected.length + " dev") : "on")
                    interactive: true
                    active: Ui.popup === "bt" && bar.here
                    onClicked: bar.pop("bt")
                }
                Chip {
                    id: volChip
                    visible: Config.barHas("vol")
                    label: "VOL"
                    glyph: bar.iconsOnly ? bar.volGlyph() : bar.glyphs ? Theme.gVolume : ""
                    value: bar.iconsOnly ? "" : Audio.muted ? "mute" : Math.round(Audio.volume * 100) + "%"
                    interactive: true
                    active: Ui.popup === "audio" && bar.here
                    onClicked: bar.pop("audio")
                    onMiddleClicked: Audio.toggleMute()
                    onWheel: delta => Audio.step(delta > 0 ? 0.05 : -0.05)
                }
                Chip {
                    visible: Audio.micReady && Audio.micMuted && Config.barHas("mic")
                    label: "MIC"
                    glyph: bar.iconsOnly ? Theme.g(0xF036D) : bar.glyphs ? Theme.gMic : ""
                    value: bar.iconsOnly ? "" : "mute"
                    alert: true
                    interactive: true
                    onClicked: Audio.toggleMic()
                }
                Chip {
                    id: batChip
                    visible: SysMon.batPct >= 0 && Config.barHas("bat")
                    label: SysMon.batStatus === "Charging" ? "CHG" : "BAT"
                    glyph: bar.iconsOnly ? bar.batGlyph() : Config.barLabelStyle === "nerd"
                        ? (SysMon.batStatus === "Charging" ? Theme.gBatteryCharging : Theme.gBattery)
                        : ""
                    value: bar.iconsOnly && SysMon.batPct >= 95 && SysMon.batStatus !== "Discharging" ? "" : SysMon.batPct + "%"
                    alert: SysMon.batPct <= 15 && SysMon.batStatus !== "Charging"
                    interactive: true
                    active: Ui.popup === "battery" && bar.here
                    onClicked: bar.pop("battery")
                }
                Chip {
                    visible: Kbd.current !== "" && Config.barHas("kbd")
                    label: "KBD"
                    glyph: bar.glyphs ? Theme.gKeyboard : ""
                    value: bar.iconsOnly ? Kbd.current.toUpperCase() : Kbd.current
                    interactive: true
                    onClicked: Kbd.next()
                }
                Separator { Layout.preferredHeight: 22; visible: !Config.barIslands && bar.controlsVisible && (bar.actionsVisible || bar.trayVisible || bar.tailVisible) }
                BarButton {
                    visible: Config.barHas("clip")
                    text: "CLIP"
                    active: Ui.launcher && Ui.launcherPrefix === ";"
                    onClicked: { bar.target(); Ui.openClipboard() }
                }
                BarButton {
                    id: shotButton
                    visible: Config.barHas("shot")
                    text: "SHOT"
                    active: Ui.popup === "shot" && bar.here
                    onClicked: bar.pop("shot")
                }
                BarButton {
                    visible: Config.barHas("nite")
                    text: "NITE"
                    active: Display.night
                    onClicked: Display.toggleNight()
                }
                Separator { Layout.preferredHeight: 22; visible: !Config.barIslands && bar.actionsVisible && (bar.trayVisible || bar.tailVisible) }
                Tray {
                    id: tray
                    barWindow: bar
                    visible: bar.trayVisible
                    compact: bar.workstation
                    fold: compact ? Math.max(2, Math.min(8, Math.floor(frame.width / 240))) : 4
                }
            }
            Separator { property string grp: "status"; Layout.preferredHeight: 22; visible: bar.defaultOrder && (!Config.barIslands && bar.trayVisible && bar.tailVisible) }
            BarButton {
                property string grp: "tail"
                id: panelsButton
                visible: Config.barHas("panels")
                text: "PANELS"
                active: Ui.popup === "panels" && bar.here
                onClicked: bar.pop("panels")
            }
            BarButton {
                property string grp: "tail"
                visible: Config.barHas("admin")
                glyph: Theme.gServer
                active: Ui.admin
                onClicked: { bar.target(); Ui.toggleAdmin() }
            }
            BarButton {
                property string grp: "tail"
                visible: Config.barHas("control")
                glyph: Theme.gControl
                active: Ui.sidebar
                badge: Notifs.history.length
                onClicked: { bar.target(); Ui.toggleSidebar() }
            }
            Clock {
                property string grp: "tail"
                id: clock
                Layout.fillHeight: true
                visible: Config.barHas("clock") && !Config.barCenterClock
                active: Ui.popup === "calendar" && bar.here
                onClicked: bar.pop("calendar")
            }
            // The panel's action button: your name, and behind it lock, sleep, log out, restart, shut down.
            BarButton {
                property string grp: "tail"
                id: sessionButton
                visible: Config.barHas("session")
                text: Quickshell.env("USER") || "session"
                active: Menus.shown && Menus.owner === "session"
                onClicked: {
                    const at = sessionButton.mapToItem(null, sessionButton.width, sessionButton.height)
                    Menus.open(Menus.session(), at.x + Config.barMargin - 150, Config.barPosition === "bottom" ? 100000 : at.y + Config.barMargin, bar.screen, "session")
                }
            }
            // Show-desktop sliver: a narrow glass strip at the far right.
            Rectangle {
                property string grp: "end"
                visible: bar.glass
                Layout.preferredWidth: 12
                Layout.fillHeight: true
                Layout.rightMargin: -6
                color: sliver.containsMouse ? Qt.alpha("white", 0.28) : Qt.alpha("white", 0.08)
                border.width: 1; border.color: Qt.alpha("white", sliver.containsMouse ? 0.7 : 0.35)
                Behavior on color { ColorAnimation { duration: 150 } }
                MouseArea { id: sliver; anchors.fill: parent; hoverEnabled: true; onClicked: KWin.showDesktop() }
            }
        }
    }

    MediaPopup {
        anchorWindow: bar
        anchorItem: Config.mediaPosition === "center" ? centerTicker
                  : Config.mediaPosition === "right" ? rightTicker
                  : ticker
        shown: Ui.media && bar.here
    }

    NetPopup { barWindow: bar; anchorItem: netChip }
    BtPopup { barWindow: bar; anchorItem: btChip }
    AudioPopup { barWindow: bar; anchorItem: volChip }
    // Clickable battery tray popup.
    BatteryPopup { barWindow: bar; anchorItem: batChip }
    ShotPopup { barWindow: bar; anchorItem: shotButton }
    CalendarPopup { barWindow: bar; anchorItem: bar.calendarAnchor }
    PanelsPopup { barWindow: bar; anchorItem: panelsButton }
}
