// Sidebar.qml — control center: media, resources, notification history, session.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components
import qs.modules.notifications

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]
    readonly property string panelStyle: Config.controlStyle || "hud"
    readonly property bool compactStyle: panelStyle === "compact"
    readonly property bool classicStyle: panelStyle === "classic"
    readonly property bool dashboardStyle: panelStyle === "dashboard"
    readonly property bool cardsStyle: panelStyle === "cards"          // tiles, rings and a greeting (STANDARD)
    // cards: room inside the window for the panel's soft shadow, so it is not cut, and the panel's edge lines up with the
    // floating bar's (barMargin + shadow from the screen edge)
    readonly property int inset: cardsStyle && Theme.shadowBlur > 0 ? Theme.shadow : 0
    // a short screen: tiles in one line (disc beside the words) so the list of notifications keeps its room
    readonly property bool shortScreen: (screen ? screen.height : 1080) < 860
    readonly property int bottomPanelRoom: Config.barPosition === "bottom"
        ? Config.barHeight + Theme.shadow + Math.max(4, Config.barMargin)
        : 0
    // A detached dock is narrow and centred, so it must not shorten CONTROL.
    // Only the full-width bottom bar/panel reserves vertical room here.
    readonly property int bottomSurfaceRoom: bottomPanelRoom

    function quickLabel(key) {
        const item = QuickToggles.get(key)
        const title = item ? item.title : key
        return key === "remind" && Reminders.count > 0 && !root.cardsStyle ? title + (Theme.plain ? "  ·  " + Reminders.count : " [" + Reminders.count + "]") : title
    }
    function quickActive(key) {
        if (key === "wifi") return Net.wifiEnabled
        if (key === "bluetooth") return Bt.enabled
        if (key === "night") return Display.night
        if (key === "dnd") return Notifs.dnd
        if (key === "mute") return !Audio.muted
        if (key === "mic") return Audio.micReady && !Audio.micMuted
        if (key === "awake") return SleepLock.active
        if (key === "remind") return reminders.open
        return false
    }
    function quickGlyph(key) {
        const g = Theme.g
        if (key === "wifi") return Net.wifiEnabled ? g(0xF05A9) : g(0xF05AA)
        if (key === "bluetooth") return Bt.enabled ? (Bt.connected.length > 0 ? g(0xF00B1) : g(0xF00AF)) : g(0xF00B2)
        if (key === "night") return g(0xF0594)
        if (key === "dnd") return Notifs.dnd ? g(0xF009B) : g(0xF009C)
        if (key === "mute") return Audio.muted ? g(0xF0581) : g(0xF057E)
        if (key === "mic") return Audio.micMuted ? g(0xF036D) : g(0xF036C)
        if (key === "awake") return g(0xF0176)
        if (key === "remind") return g(0xF0020)
        if (key === "mail") return g(0xF01EE)
        return g(0xF0614)
    }
    // what the toggle is doing now, in words: the answer to "what happens if I press it"
    function quickState(key) {
        const on = quickActive(key)
        if (!quickEnabled(key)) return "Unavailable"
        if (key === "wifi") {
            if (!Net.wifiEnabled) return "Off"
            const here = (Net.networks || []).find(n => n.active)
            return here ? here.ssid : Net.type === "ethernet" ? "On · wired in use" : "On"
        }
        if (key === "bluetooth") return !Bt.enabled ? "Off" : Bt.connected.length === 1 ? Bt.connected[0].name
            : Bt.connected.length > 1 ? Bt.connected.length + " devices" : "On"
        if (key === "night") return on ? "Warm screen" : "Off"
        if (key === "dnd") return on ? "Silenced" : "Off"
        if (key === "mute") return on ? "On" : "Muted"
        if (key === "mic") return on ? "Listening" : "Muted"
        if (key === "awake") return on ? "Staying awake" : "Off"
        if (key === "remind") return Reminders.count > 0 ? Reminders.count + " set" : "None"
        if (key === "mail") return "Open"
        return "Run"
    }
    function quickEnabled(key) {
        if (key === "bluetooth") return Bt.available
        if (key === "mic") return Audio.micReady
        return true
    }
    function triggerQuick(key) {
        if (key === "wifi") Net.setWifi(!Net.wifiEnabled)
        else if (key === "bluetooth") Bt.toggle()
        else if (key === "night") Display.toggleNight()
        else if (key === "dnd") Notifs.dnd = !Notifs.dnd
        else if (key === "mute") Audio.toggleMute()
        else if (key === "mic") Audio.toggleMic()
        else if (key === "awake") SleepLock.toggle()
        else if (key === "remind") reminders.open = !reminders.open
        else if (key === "mail") Quickshell.execDetached(["xdg-open", "mailto:"])
        else {
            const item = QuickToggles.get(key)
            if (item && item.command) Quickshell.execDetached(["sh", "-lc", item.command])
        }
    }

    anchors { top: true; right: true; bottom: true }
    readonly property int barRoom: Config.barHeight + 2 * Config.barMargin
    margins {
        top: Config.barPosition !== "top" ? Math.max(6, Config.barMargin) : barRoom + Theme.shadow + 6
        right: Config.barMargin + (Config.barPosition === "right" ? DeskWidgets.barKeeps : 0)      // beside a bar on the right edge (ROADMAP 7.2)
        // Reserve the space in the layer-surface itself. A visual margin on
        // the Box still left an invisible input window over the bottom bar.
        bottom: Config.barMargin + root.bottomSurfaceRoom
    }
    exclusionMode: ExclusionMode.Ignore
    implicitWidth: 2 * inset + Math.min((screen ? screen.width : 1920) - 16,
        Math.round((cardsStyle ? 452 : dashboardStyle ? 500 : classicStyle ? 430 : compactStyle ? 350 : 400) * Math.max(0.85, Theme.fontNormal / 14)))
    color: "transparent"
    visible: rev.shown && !Config.prefsPanes && Config.controlStyle !== "looking-glass"        // stays while it glides away

    Loader {
        active: Config.controlStyle === "looking-glass" && !Config.prefsPanes
        source: "LookingGlassControl.qml"
    }

    BackgroundEffect.blurRegion: Theme.aeroBar ? controlGlass.blurRegion : null
    WlrLayershell.namespace: "zoria-sidebar"
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.OnDemand

    // CONTROL glides in from the right edge and fades up (components/Reveal.qml), and leaves the same way
    Reveal {
        id: rev
        anchors.fill: parent
        open: Ui.sidebar
        edge: "right"
        distance: 36
    Box {
        anchors.fill: parent
        anchors.margins: root.inset
        ceremonial: true
        brackets: root.panelStyle === "hud" || root.compactStyle
        bare: Theme.aeroBar
        shadowEnabled: !Theme.aeroBar
        color: Theme.aeroBar ? "transparent" : Theme.glassOverlay
        focus: true
        Keys.onEscapePressed: Ui.closeSidebar()

        // AERO: glass frame around an opaque body; the flyout rises from the tray
        GlassFrame {
            id: controlGlass
            anchors.fill: parent
            visible: Theme.aeroBar
            body: Theme.bgAlt
        }

        Flickable {
            id: controlScroll
            anchors.fill: parent
            anchors.margins: (Theme.aeroBar ? 8 : 0) + (root.compactStyle ? 7 : root.cardsStyle ? Theme.pad + 4 : root.dashboardStyle ? Theme.pad + 3 : Theme.pad)
            anchors.topMargin: (Theme.aeroBar ? 8 : 0) + (root.compactStyle ? 7 : root.cardsStyle ? Theme.pad + 4 : root.dashboardStyle ? Theme.pad + 3 : Theme.pad)
            contentWidth: width
            contentHeight: Math.max(height, controlGrid.implicitHeight)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
        GridLayout {
            id: controlGrid
            width: controlScroll.width
            height: Math.max(controlScroll.height, implicitHeight)
            columns: 1
            rowSpacing: root.compactStyle ? 5 : root.cardsStyle ? Theme.gap + 6 : root.dashboardStyle ? Theme.gap + 3 : Theme.gap
            columnSpacing: 0

            Greeting {
                Layout.row: 0
                Layout.fillWidth: true
                visible: root.cardsStyle
                onCloseRequested: Ui.closeSidebar()
            }
            ColumnLayout {
                Layout.row: 0
                Layout.fillWidth: true
                visible: !root.cardsStyle
                spacing: controlGrid.rowSpacing
                RowLayout {
                    Layout.fillWidth: true
                    TypeText {
                        Layout.fillWidth: true
                        content: Theme.plain ? "Control" : root.classicStyle ? "CONTROL"
                            : root.dashboardStyle ? "// SYSTEM DASHBOARD"
                            : root.compactStyle ? "// QUICK CONTROL"
                            : "// CONTROL"
                        font.family: Theme.fontDisplay
                        font.pixelSize: Theme.fontLarge
                    }
                    Btn { label: Theme.gClose; fontSize: 14; onClicked: Ui.closeSidebar() }
                }
                Loader {                                   // who is here (the tonal CONTROL greets instead)
                    active: Config.controlScan && !root.cardsStyle && root.visible
                    visible: active
                    Layout.fillWidth: true
                    source: "IdentStrip.qml"
                }
            }

            // --- quick toggles
            GridLayout {                       // tiles (cards)
                Layout.row: 1 + ControlLayout.row("quick") * 10
                Layout.fillWidth: true
                visible: ControlLayout.shown("quick") && root.cardsStyle
                columns: QuickToggles.columns
                columnSpacing: 8
                rowSpacing: 8
                Repeater {
                    model: root.cardsStyle ? QuickToggles.visibleIds : []
                    QuickTile {
                        required property string modelData
                        compact: root.shortScreen
                        Layout.fillWidth: true
                        Layout.preferredWidth: 10
                        Layout.row: (QuickToggles.get(modelData) || ({ row: 0 })).row
                        Layout.column: (QuickToggles.get(modelData) || ({ column: 0 })).column
                        Layout.columnSpan: (QuickToggles.get(modelData) || ({ span: 1 })).span
                        glyph: root.quickGlyph(modelData)
                        title: root.quickLabel(modelData)
                        // a renamed tile keeps its own name; the built-in ones have a short one
                        shortTitle: (QuickToggles.get(modelData) || {}).title === (QuickToggles.defaults.find(d => d.id === modelData) || {}).title ? (QuickToggles.shortTitles[modelData] || "") : ""
                        subtitle: root.quickState(modelData)
                        on: root.quickActive(modelData)
                        enabled: root.quickEnabled(modelData)
                        onClicked: root.triggerQuick(modelData)
                    }
                }
            }
            GridLayout {
                Layout.row: 1 + ControlLayout.row("quick") * 10
                Layout.fillWidth: true
                visible: ControlLayout.shown("quick") && !root.cardsStyle
                columns: QuickToggles.columns
                columnSpacing: 6
                rowSpacing: 6
                Repeater {
                    model: root.cardsStyle ? [] : QuickToggles.visibleIds
                    Btn {
                        required property string modelData
                        Layout.fillWidth: true
                        Layout.row: (QuickToggles.get(modelData) || ({ row: 0 })).row
                        Layout.column: (QuickToggles.get(modelData) || ({ column: 0 })).column
                        Layout.columnSpan: (QuickToggles.get(modelData) || ({ span: 1 })).span
                        label: root.quickLabel(modelData)
                        active: root.quickActive(modelData)
                        enabled: root.quickEnabled(modelData)
                        onClicked: root.triggerQuick(modelData)
                    }
                }
            }

            ReminderBox {
                id: reminders
                Layout.row: 1 + ControlLayout.row("reminders") * 10
                Layout.fillWidth: true
                visible: ControlLayout.shown("reminders") && (open || Reminders.count > 0)
            }

            ControlBlocksPanel {
                Layout.row: 1 + ControlLayout.row("custom") * 10
                Layout.fillWidth: true
                visible: ControlLayout.shown("custom") && ControlBlocks.items.length > 0
            }

            // --- power profile (own file: a missing UPower module must not break CONTROL)
            Loader {
                Layout.row: 1 + ControlLayout.row("power") * 10
                Layout.fillWidth: true
                Layout.preferredHeight: item ? item.implicitHeight : 0
                visible: ControlLayout.shown("power")
                source: "PowerModes.qml"
            }

            // Sliders follow the layout width; text meters grow as well as shrink.
            ColumnLayout {                     // thick sliders with the icon inside (cards)
                Layout.row: 1 + ControlLayout.row("sliders") * 10
                Layout.fillWidth: true
                visible: ControlLayout.shown("sliders") && root.cardsStyle
                spacing: 8
                PillSlider {
                    visible: !Config.arcana
                    Layout.fillWidth: true
                    label: "Volume"
                    glyph: Audio.muted || Audio.volume <= 0 ? Theme.g(0xF0581) : Audio.volume < 0.34 ? Theme.g(0xF057F) : Audio.volume < 0.67 ? Theme.g(0xF0580) : Theme.g(0xF057E)
                    value: Audio.volume
                    muted: Audio.muted
                    onMoved: v => Audio.setVolume(v)
                    onGlyphClicked: Audio.toggleMute()
                }
                PillSlider {
                    Layout.fillWidth: true
                    visible: Display.brightnessAvailable && !Config.arcana
                    label: "Brightness"
                    glyph: Theme.g(0xF00E0)
                    value: Display.brightness
                    onMoved: v => Display.setBrightness(v)
                }
                Loader {                       // the aces: a sword for the sound, a wand for the light (VESPER)
                    Layout.fillWidth: true
                    active: Config.arcana
                    visible: active
                    sourceComponent: Column {
                        spacing: 2
                        AceSlider {
                            width: parent.width
                            ace: "sword"
                            label: "Volume"
                            glyph: Audio.muted || Audio.volume <= 0 ? Theme.g(0xF0581) : Audio.volume < 0.34 ? Theme.g(0xF057F) : Audio.volume < 0.67 ? Theme.g(0xF0580) : Theme.g(0xF057E)
                            value: Audio.volume
                            muted: Audio.muted
                            onMoved: v => Audio.setVolume(v)
                            onGlyphClicked: Audio.toggleMute()
                        }
                        AceSlider {
                            width: parent.width
                            visible: Display.brightnessAvailable
                            ace: "wand"
                            label: "Brightness"
                            glyph: Theme.g(0xF00E0)
                            value: Display.brightness
                            onMoved: v => Display.setBrightness(v)
                        }
                    }
                }
            }
            ColumnLayout {
                Layout.row: 1 + ControlLayout.row("sliders") * 10
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                visible: ControlLayout.shown("sliders") && !root.cardsStyle
                spacing: 2
                AsciiSlider {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    autoCells: true
                    label: "VOL"
                    nerdIcon: "󰕾"
                    value: Audio.volume
                    muted: Audio.muted
                    cells: 30
                    onMoved: v => Audio.setVolume(v)
                    onLabelClicked: Audio.toggleMute()
                }
                AsciiSlider {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    autoCells: true
                    visible: Display.brightnessAvailable
                    label: "DISP"
                    nerdIcon: "󰃠"
                    value: Display.brightness
                    cells: 30
                    onMoved: v => Display.setBrightness(v)
                }
            }

            TodayDuties {                          // today's open tasks and habits (STRATA), only while there are any
                Layout.row: 2 + ControlLayout.row("reminders") * 10
                Layout.fillWidth: true
            }

            MediaCard {
                Layout.row: 1 + ControlLayout.row("media") * 10
                Layout.fillWidth: true
                visible: ControlLayout.shown("media") && Media.hasTrack       // no empty card when nothing plays
                fullTitle: root.dashboardStyle
            }

            // --- what is next in your calendars (services/Agenda.qml); nothing when nothing is coming
            Rectangle {
                id: agenda
                Layout.row: 1 + ControlLayout.row("agenda") * 10
                Layout.fillWidth: true
                readonly property var next: { Agenda.events; return Agenda.upcoming(3) }
                visible: ControlLayout.shown("agenda") && next.length > 0
                radius: root.cardsStyle ? 18 : Theme.radius
                color: root.cardsStyle ? Theme.alpha(Theme.fg, 0.045) : Theme.bgAlt
                border.width: root.cardsStyle ? 0 : 1
                border.color: Theme.lineDim
                implicitHeight: agendaColumn.implicitHeight + 2 * (root.cardsStyle ? 14 : Theme.pad)
                Column {
                    id: agendaColumn
                    anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                    anchors.margins: root.cardsStyle ? 14 : Theme.pad
                    spacing: 7
                    Txt {
                        text: Theme.say("UP NEXT")
                        color: root.cardsStyle ? Theme.fg : Theme.fgDim
                        font.pixelSize: root.cardsStyle ? Theme.fontNormal : Theme.fontSmall
                        font.weight: root.cardsStyle ? Font.DemiBold : Font.Bold
                    }
                    Repeater {
                        model: agenda.next
                        Row {
                            required property var modelData
                            width: agendaColumn.width
                            spacing: 10
                            Rectangle { width: 3; height: line.implicitHeight; radius: 1.5; color: Theme.accent }
                            Column {
                                id: line
                                width: parent.width - 13
                                Txt { width: parent.width; text: modelData.title; elide: Text.ElideRight; font.weight: Font.DemiBold }
                                Txt {
                                    width: parent.width
                                    text: Agenda.when(modelData) + (modelData.location !== "" ? "  ·  " + modelData.location : "")
                                    color: Theme.fgDim
                                    font.pixelSize: Theme.fontSmall
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }

            // --- what you usually listen to in the app you are in
            RowLayout {
                Layout.row: 1 + ControlLayout.row("soundtrack") * 10
                Layout.fillWidth: true
                visible: ControlLayout.shown("soundtrack") && !!Soundtrack.suggestion
                spacing: 6
                Txt {
                    text: Theme.say("SOUNDTRACK")
                    color: Theme.fgFaint
                    font.pixelSize: 10
                    font.bold: true
                }
                Txt {
                    Layout.fillWidth: true
                    text: Soundtrack.suggestion ? Soundtrack.app + " → " + Soundtrack.suggestion.key : ""
                    color: Theme.fgDim
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                }
                Btn { label: "PLAY"; fontSize: 10; onClicked: Soundtrack.play(Soundtrack.suggestion) }
                Btn {
                    label: Theme.gClose
                    fontSize: 10
                    flat: true
                    onClicked: Soundtrack.forget(Soundtrack.app, Soundtrack.suggestion.key)
                }
            }

            // --- resources at a glance: rings (cards)
            Rectangle {
                Layout.row: 1 + ControlLayout.row("resources") * 10
                Layout.fillWidth: true
                visible: ControlLayout.shown("resources") && root.cardsStyle
                radius: Theme.soft(18)
                color: Theme.alpha(Theme.fg, 0.045)
                implicitHeight: rings.implicitHeight + 22
                RowLayout {
                    id: rings
                    anchors.fill: parent
                    anchors.margins: 11
                    spacing: 6
                    Item { Layout.fillWidth: true }
                    RingGauge { size: 56; value: SysMon.cpu; label: "Processor"; glyph: Theme.g(0xF0EE0) }
                    Item { Layout.fillWidth: true }
                    RingGauge { size: 56; value: SysMon.mem; label: "Memory"; glyph: Theme.g(0xF035B); text: SysMon.fmtBytes(SysMon.memUsed) }
                    Item { Layout.fillWidth: true }
                    RingGauge { size: 56; value: SysMon.disk; label: "Disk"; glyph: Theme.g(0xF02CA) }
                    Item { Layout.fillWidth: true; visible: SysMon.temp > 0 }
                    RingGauge { size: 56; visible: SysMon.temp > 0; value: SysMon.temp / 100; label: "Heat"; glyph: Theme.g(0xF050F); text: Math.round(SysMon.temp) + "°" }
                    Item { Layout.fillWidth: true }
                }
            }
            Box {
                Layout.row: 1 + ControlLayout.row("resources") * 10
                Layout.fillWidth: true
                visible: ControlLayout.shown("resources") && !root.cardsStyle
                color: Theme.bgAlt
                border.color: Theme.lineDim
                implicitHeight: res.implicitHeight + 2 * Theme.pad

                GridLayout {
                    id: res
                    anchors.fill: parent
                    anchors.margins: Theme.pad
                    columns: 3
                    columnSpacing: 8
                    rowSpacing: 2

                    Txt { text: "CPU"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                    AsciiBar { value: SysMon.cpu; nerdIcon: "󰍛"; cells: root.dashboardStyle ? 30 : root.compactStyle ? 16 : 22 }
                    Txt { text: Math.round(SysMon.cpu * 100) + "%"; font.pixelSize: Theme.fontSmall }

                    Txt { text: Theme.say("MEM"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                    AsciiBar { value: SysMon.mem; nerdIcon: "󰘚"; cells: root.dashboardStyle ? 30 : root.compactStyle ? 16 : 22 }
                    Txt { text: SysMon.fmtBytes(SysMon.memUsed); font.pixelSize: Theme.fontSmall }

                    Txt { text: Theme.say("DISK"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                    AsciiBar { value: SysMon.disk; nerdIcon: "󰋊"; cells: root.dashboardStyle ? 30 : root.compactStyle ? 16 : 22 }
                    Txt { text: Math.round(SysMon.disk * 100) + "%"; font.pixelSize: Theme.fontSmall }
                }
            }

            // --- notification history
            RowLayout {
                Layout.row: 1 + ControlLayout.row("notifications") * 10
                Layout.fillWidth: true
                visible: ControlLayout.shown("notifications")
                Txt {
                    Layout.fillWidth: !root.cardsStyle
                    text: root.cardsStyle ? "Notifications"
                        : Theme.plain ? "Notifications  ·  " + Notifs.history.length : "NOTIFICATIONS [" + Notifs.history.length + "]"
                          + (Notifs.groupKeys.length < Notifs.history.length ? " · " + Notifs.groupKeys.length + " APPS" : "")
                    color: root.cardsStyle ? Theme.fg : Theme.fgDim
                    font.pixelSize: root.cardsStyle ? Theme.fontNormal : Theme.fontSmall
                    font.weight: root.cardsStyle ? Font.DemiBold : Font.Bold
                }
                Rectangle {                     // the count, as a small pill (cards)
                    visible: root.cardsStyle && Notifs.history.length > 0
                    implicitWidth: Math.max(implicitHeight, countText.implicitWidth + 12)
                    implicitHeight: 20
                    radius: 10
                    color: Theme.accentSoft
                    Txt { id: countText; anchors.centerIn: parent; text: Notifs.history.length; color: Theme.accent; font.pixelSize: 11; font.weight: Font.DemiBold }
                }
                Item { Layout.fillWidth: true; visible: root.cardsStyle }
                Btn {
                    label: root.cardsStyle ? (Notifs.dnd ? "Silenced" : "") : ""
                    visible: root.cardsStyle && Notifs.dnd
                    flat: true; fontSize: Theme.fontSmall
                    onClicked: Notifs.dnd = false
                }
                Btn { label: root.cardsStyle ? "Clear all" : Theme.plain ? "Clear all" : "CLEAR"; flat: root.cardsStyle; visible: !root.cardsStyle || Notifs.history.length > 0
                      enabled: Notifs.history.length > 0; onClicked: Notifs.clearAll() }
            }

            ListView {
                Layout.row: 2 + ControlLayout.row("notifications") * 10
                Layout.fillWidth: true
                Layout.fillHeight: true
                // a small screen scrolls the panel rather than squeezing the list to nothing (cards)
                Layout.minimumHeight: root.cardsStyle ? (count > 0 ? 150 : 96) : 0
                visible: ControlLayout.shown("notifications")
                clip: true
                spacing: root.compactStyle ? 4 : 6
                model: ScriptModel { values: Notifs.groupKeys }
                delegate: NotificationGroup {
                    required property string modelData
                    width: ListView.view.width
                    groupKey: modelData
                }

                Txt {
                    anchors.centerIn: parent
                    visible: parent.count === 0 && !root.cardsStyle
                    text: "-- no notifications --"
                    color: Theme.fgFaint
                }
                Column {                        // an empty list says so kindly (cards)
                    anchors.centerIn: parent
                    visible: parent.count === 0 && root.cardsStyle
                    spacing: 6
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: Notifs.dnd ? Theme.g(0xF009B) : Theme.g(0xF009C)
                        color: Theme.fgFaint
                        font.family: Theme.font
                        font.pixelSize: 30
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "You're all caught up"
                        color: Theme.fgDim
                        font.family: Theme.font
                        font.pixelSize: Theme.fontNormal
                        font.weight: Font.Medium
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: Notifs.dnd ? "Do not disturb is on" : "New notifications will wait here"
                        color: Theme.fgFaint
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                    }
                }
            }

            // --- session
            RowLayout {
                Layout.row: 1 + ControlLayout.row("session") * 10
                Layout.fillWidth: true
                visible: ControlLayout.shown("session")
                spacing: 6
                Btn { Layout.fillWidth: true; label: Theme.gLock; fontSize: 16; onClicked: Compositor.lock() }
                Btn { Layout.fillWidth: true; label: Theme.gSleep; fontSize: 16; confirm: true; onClicked: Quickshell.execDetached(["systemctl", "suspend"]) }
                Btn { Layout.fillWidth: true; visible: Compositor.canHibernate; label: "⏾"; fontSize: 16; confirm: true; onClicked: Compositor.hibernate() }
                Btn { Layout.fillWidth: true; label: Theme.gLogout; fontSize: 16; confirm: true; danger: true
                      onClicked: Compositor.logout() }
                Btn { Layout.fillWidth: true; label: Theme.gRestart; fontSize: 16; confirm: true; danger: true; onClicked: Quickshell.execDetached(["systemctl", "reboot"]) }
                Btn { Layout.fillWidth: true; label: Theme.gPower; fontSize: 16; confirm: true; danger: true; onClicked: Quickshell.execDetached(["systemctl", "poweroff"]) }
            }
        }

        }
        Crt { anchors.fill: parent; z: 50; running: root.visible }
    }
    }
}
