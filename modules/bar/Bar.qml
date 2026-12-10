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

    readonly property bool integrated: Config.desktopLayout === "panel" || Config.desktopLayout === "bottom-panel"
    readonly property bool atBottom: Config.barPosition === "bottom"
    anchors { top: !bar.atBottom; bottom: bar.atBottom; left: true; right: true }
    margins {
        top: Config.barInset
        bottom: Config.barInset
        left: Config.barInset
        right: Config.barInset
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
    color: "transparent"
    BackgroundEffect.blurRegion: bar.glass ? aeroGlass.blurRegion : Config.frost > 0 ? frostRegion : null
    // POLAR LIGHT: the bar is frosted (the compositor blurs what lies behind the strip)
    Region { id: frostRegion; item: frame; radius: frame.radius }
    mask: bar.orbOverhang > 0 ? aeroMask : bar.soft ? softMask : null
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
        || Config.barHas("control") || Config.barHas("clock")
    readonly property bool afterLauncherVisible: Config.barHas("workspaces") || Config.barHas("overview")
        || ticker.visible || integrated || loadVisible || transientVisible || controlsVisible
        || actionsVisible || Config.barHas("tray") || tailVisible

    Box {
        id: frame
        anchors.fill: parent
        anchors.rightMargin: Theme.shadow
        anchors.leftMargin: bar.soft ? Theme.shadow : 0
        anchors.bottomMargin: Theme.shadow
        anchors.topMargin: bar.orbOverhang + bar.halo
        glassChrome: true
        ceremonial: Config.checkerTrim
        shadowEnabled: !bar.glass     // glass casts no hard offset block
        bare: bar.glass
        color: bar.glass || Ui.ghost ? "transparent" : Theme.aeroBar ? Qt.alpha("#263e55", Config.aeroGloss * 0.2 + 0.8) : Theme.glassBar
        border.color: Ui.ghost ? Theme.lineDim : Theme.line
        brackets: !bar.integrated && Config.barStyle === "hud"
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
            visible: Config.barRule && !Ui.ghost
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

        // the hour centred between two sunburst fans (MIDNIGHT) or pocket-watch ornaments (LOOKING GLASS)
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
        RowLayout {
            opacity: Ui.ghost ? 0 : 1
            Behavior on opacity { NumberAnimation { duration: Ui.ghost ? 1800 : 150; easing.type: Easing.InOutQuad } }
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            spacing: 2

            // ---------------- left
            Item {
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
                    picture: Quickshell.shellPath("assets/app-icons/zaiac-glass.png")      // the glass tile with the hare (the user's)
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
            Separator { Layout.preferredHeight: 22; visible: !Config.barIslands && Config.barHas("launcher") && bar.afterLauncherVisible && !bar.hasOrb }
            Island {
                shown: Config.barHas("workspaces")
                Workspaces { Layout.fillHeight: true; Layout.leftMargin: 4; Layout.rightMargin: 4 }
            }
            BarButton {
                visible: Config.barHas("overview")
                glyph: Theme.gOverview
                onClicked: KWin.overview()
            }
            Separator { Layout.preferredHeight: 22; visible: ticker.visible }
            MediaTicker {
                id: ticker
                visible: Config.mediaPosition === "left" && Media.hasPlayer && Media.label !== "" && Config.barHas("media")
                onClicked: { bar.target(); Ui.toggleMedia() }
            }

            TaskStrip {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: bar.integrated || Config.panelTasks
                showPins: bar.integrated || Config.panelTaskPins
            }

            Item {
                Layout.fillWidth: !bar.integrated
                Layout.preferredWidth: centerTicker.visible ? centerTicker.implicitWidth : 0
                Layout.fillHeight: true
                MediaTicker {
                    id: centerTicker
                    anchors.centerIn: parent
                    visible: Config.mediaPosition === "center" && Media.hasPlayer && Media.label !== "" && Config.barHas("media")
                    onClicked: { bar.target(); Ui.toggleMedia() }
                }
            }
            MediaTicker {
                id: rightTicker
                visible: Config.mediaPosition === "right" && Media.hasPlayer && Media.label !== "" && Config.barHas("media")
                onClicked: { bar.target(); Ui.toggleMedia() }
            }

            // ---------------- critical warnings (services/Alerts.qml): only while one holds
            AlertChip {}

            // ---------------- retro workstation status LED bezel window (ATTACHE)
            Rectangle {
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
                            { tag: "PWR", on: true, col: "#2ee66b" },
                            { tag: "ACT", on: SysMon.cpu > 0.08, col: SysMon.cpu > 0.8 ? "#ffb020" : "#2ee66b" },
                            { tag: "NET", on: Net.online, col: "#2ee66b" },
                            { tag: "BAT", on: SysMon.batPct >= 0, col: SysMon.batStatus === "Charging" ? "#ffb020" : SysMon.batPct >= 0 && SysMon.batPct <= 15 ? "#e0382f" : "#2ee66b" }
                        ]
                        Column {
                            required property var modelData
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
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { bar.target(); Ui.toggleAdmin() }
                }
            }

            // ---------------- system load
            Chip {
                visible: Config.barHas("cpu")
                label: "CPU"
                glyph: bar.glyphs ? Theme.gCpu : ""
                value: Math.round(SysMon.cpu * 100) + "%"
                alert: SysMon.cpu > 0.9
                interactive: true
                onClicked: { bar.target(); Ui.toggleAdmin() }
            }
            Chip {
                visible: Config.barHas("mem")
                label: "MEM"
                glyph: bar.glyphs ? Theme.gMemory : ""
                value: Math.round(SysMon.mem * 100) + "%"
                alert: SysMon.mem > 0.9
                interactive: true
                onClicked: { bar.target(); Ui.toggleAdmin() }
            }
            Chip {
                visible: SysMon.gpu >= 0 && Config.barHas("gpu")
                label: "GPU"
                glyph: bar.glyphs ? Theme.gGpu : ""
                value: Math.round(SysMon.gpu * 100) + "%"
                alert: SysMon.gpu > 0.95
                interactive: true
                onClicked: { bar.target(); Ui.toggleAdmin() }
            }
            Chip {
                visible: SysMon.temp > 0 && Config.barHas("temp")
                label: "TMP"
                glyph: bar.glyphs ? Theme.gTemp : ""
                value: Math.round(SysMon.temp) + "°"
                alert: SysMon.temp > 90
            }
            Separator { Layout.preferredHeight: 22; visible: bar.loadVisible && (bar.transientVisible || bar.controlsVisible || bar.actionsVisible || Config.barHas("tray") || bar.tailVisible) }

            // ---------------- running countdown / downloads (click opens the panel)
            Chip {
                visible: !!Timers.soonest && Config.barHas("timer")
                label: "TMR"
                glyph: bar.glyphs ? Theme.gTimer : ""
                value: Timers.soonest ? Timers.fmt(Timers.remaining(Timers.soonest)) + (Timers.running.length > 1 ? " +" + (Timers.running.length - 1) : "") : ""
                interactive: true
                onClicked: { bar.target(); Panels.setOpen("timer", true) }
            }
            Chip {
                visible: Downloads.runningCount > 0 && Config.barHas("downloads")
                label: "DL"
                glyph: bar.glyphs ? Theme.gDownload : ""
                value: Downloads.runningCount + (Downloads.queuedCount ? "+" + Downloads.queuedCount : "")
                interactive: true
                onClicked: { bar.target(); Panels.setOpen("dl", true) }
            }

            // ---------------- game mode, only while on (click to leave)
            Chip {
                visible: Game.active && Config.barHas("game")
                label: "GAME"
                glyph: bar.glyphs ? Theme.gGamepad : ""
                value: "on"
                interactive: true
                onClicked: Game.setActive(false)
            }

            // ---------------- screen recording, only while it runs (click to stop)
            Chip {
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
                visible: SleepLock.active && Config.barHas("awake")
                label: "AWAKE"
                glyph: bar.glyphs ? Theme.gAwake : ""
                value: "on"
                interactive: true
                onClicked: SleepLock.setActive(false)
            }

            // ---------------- the state of the machine and the tray: one island under the tonal language
            Island {
                shown: bar.controlsVisible || bar.actionsVisible || Config.barHas("tray")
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
                Separator { Layout.preferredHeight: 22; visible: !Config.barIslands && bar.controlsVisible && (bar.actionsVisible || Config.barHas("tray") || bar.tailVisible) }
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
                Separator { Layout.preferredHeight: 22; visible: !Config.barIslands && bar.actionsVisible && (Config.barHas("tray") || bar.tailVisible) }
                Tray { barWindow: bar; visible: Config.barHas("tray") }
            }
            Separator { Layout.preferredHeight: 22; visible: !Config.barIslands && Config.barHas("tray") && bar.tailVisible }
            BarButton {
                id: panelsButton
                visible: Config.barHas("panels")
                text: "PANELS"
                active: Ui.popup === "panels" && bar.here
                onClicked: bar.pop("panels")
            }
            BarButton {
                visible: Config.barHas("admin")
                glyph: Theme.gServer
                active: Ui.admin
                onClicked: { bar.target(); Ui.toggleAdmin() }
            }
            BarButton {
                visible: Config.barHas("control")
                glyph: Theme.gControl
                active: Ui.sidebar
                badge: Notifs.history.length
                onClicked: { bar.target(); Ui.toggleSidebar() }
            }
            Clock {
                id: clock
                Layout.fillHeight: true
                visible: Config.barHas("clock") && !Config.barCenterClock
                active: Ui.popup === "calendar" && bar.here
                onClicked: bar.pop("calendar")
            }
            // The panel's action button: your name, and behind it lock, sleep, log out, restart, shut down.
            BarButton {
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
