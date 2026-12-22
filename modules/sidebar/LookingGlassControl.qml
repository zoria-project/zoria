// LookingGlassControl.qml — dedicated Wonderland Control Salon for WONDERLAND, TEA PARTY and RED COURT
// (`config.controlStyle: "looking-glass"`):
//   - Live ticking brass pocket-watch & surrealist greeting banner
//   - Quick Wonderland variant & wallpaper switcher strip (WONDERLAND · TEA PARTY · RED COURT)
//   - Gilded double-rimmed mirror quick-toggle cards with live status subtitles
//   - Brass & orchid pill sliders for sound and display brightness
//   - Media card, pocket-watch circular resource dials, agenda, notification mirror list and session footer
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

    readonly property int inset: Theme.shadowBlur > 0 ? Theme.shadow : 0
    readonly property bool shortScreen: (screen ? screen.height : 1080) < 860
    readonly property int bottomPanelRoom: Config.barPosition === "bottom"
        ? Config.barHeight + Theme.shadow + Math.max(4, Config.barMargin)
        : 0
    readonly property int barRoom: Config.barHeight + 2 * Config.barMargin

    property date now: new Date()
    property int tickRev: 0

    Timer {
        interval: 1000
        running: root.visible && Ui.sidebar
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            root.now = new Date()
            root.tickRev++
            watchDial.requestPaint()
        }
    }

    anchors { top: true; right: true; bottom: true }
    margins {
        top: Config.barPosition !== "top" ? Math.max(6, Config.barMargin) : barRoom + Theme.shadow + 6
        right: Config.barMargin + (Config.barPosition === "right" ? DeskWidgets.barKeeps : 0)      // beside a bar on the right edge (ROADMAP 7.2)
        bottom: Config.barMargin + bottomPanelRoom
    }
    exclusionMode: ExclusionMode.Ignore
    implicitWidth: 2 * inset + Math.min((screen ? screen.width : 1920) - 16, Theme.px(476))
    color: "transparent"
    visible: rev.shown && Config.controlStyle === "looking-glass" && !Config.prefsPanes

    WlrLayershell.namespace: "zoria-sidebar"
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.OnDemand

    // a card is named after the thing, and lit while that thing is on (the shared list names some after the act:
    // "Speaker mute", "No sleep", which read as the opposite of the state under them)
    function quickLabel(key) {
        if (key === "mute") return "Sound"
        if (key === "mic") return "Microphone"
        if (key === "awake") return "Stay awake"
        if (key === "night") return "Night light"
        if (key === "dnd") return "Do not disturb"
        if (key === "remind") return "Reminders"
        const item = QuickToggles.get(key)
        return item ? item.title : key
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
    function quickState(key) {
        const on = quickActive(key)
        if (!quickEnabled(key)) return "Unavailable"
        if (key === "wifi") {
            if (!Net.wifiEnabled) return "Off"
            const here = (Net.networks || []).find(n => n.active)
            return here ? here.ssid : Net.type === "ethernet" ? "Wired" : "On"
        }
        if (key === "bluetooth") return !Bt.enabled ? "Off" : Bt.connected.length === 1 ? Bt.connected[0].name
            : Bt.connected.length > 1 ? Bt.connected.length + " devices" : "Ready"
        if (key === "night") return on ? "Warm lamp" : "Off"
        if (key === "dnd") return on ? "Hushed" : "Off"
        if (key === "mute") return on ? Math.round(Audio.volume * 100) + "%" : "Muted"
        if (key === "mic") return on ? "Live" : "Muted"
        if (key === "awake") return on ? "Never sleeps" : "Sleeps when idle"
        if (key === "remind") return Reminders.count > 0 ? Reminders.count + " waiting" : "None set"
        if (key === "mail") return "Write a letter"
        return "Invoke"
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

    Reveal {
        id: rev
        anchors.fill: parent
        open: Ui.sidebar && Config.controlStyle === "looking-glass"
        edge: "right"
        distance: 38

        Box {
            anchors.fill: parent
            anchors.margins: root.inset
            ceremonial: true
            brackets: false
            color: Theme.glassOverlay
            focus: true
            Keys.onEscapePressed: Ui.closeSidebar()

            Flickable {
                id: salonScroll
                anchors.fill: parent
                anchors.margins: Theme.pad + 2
                contentWidth: width
                contentHeight: Math.max(height, salonCol.implicitHeight)
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                ColumnLayout {
                    id: salonCol
                    width: salonScroll.width
                    height: Math.max(salonScroll.height, implicitHeight)
                    spacing: Theme.gap + 2

                    // ------------------------------------------------ 1. Pocket-Watch Header Card
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: headerRow.implicitHeight + 22
                        radius: Math.min(Theme.radius, Theme.px(12))
                        color: Theme.bgAlt
                        border.width: 1
                        border.color: Qt.alpha(Theme.amber, 0.5)

                        Rectangle {
                            anchors.fill: parent; anchors.margins: 3
                            radius: Math.max(0, parent.radius - 3)
                            color: "transparent"
                            border.width: 1
                            border.color: Qt.alpha(Theme.accent, 0.25)
                        }

                        RowLayout {
                            id: headerRow
                            anchors.fill: parent
                            anchors.margins: 11
                            spacing: 12

                            Canvas {
                                id: watchDial
                                Layout.preferredWidth: Theme.px(46)
                                Layout.preferredHeight: Theme.px(46)
                                onPaint: {
                                    const unusedRev = root.tickRev
                                    void unusedRev
                                    const ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)
                                    const cx = width / 2, cy = height / 2 + 2, r = Math.min(width, height) * 0.39
                                    ctx.fillStyle = Qt.alpha(Theme.amber, 0.1)
                                    ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.fill()
                                    ctx.strokeStyle = Theme.amber
                                    ctx.lineWidth = 1.6
                                    ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.stroke()
                                    ctx.beginPath(); ctx.arc(cx, cy - r - 3, 2.5, 0, Math.PI * 2); ctx.stroke()
                                    for (let i = 0; i < 12; i++) {
                                        const a = i * Math.PI / 6
                                        ctx.beginPath()
                                        ctx.moveTo(cx + Math.cos(a) * (r - (i % 3 === 0 ? 3.5 : 2)), cy + Math.sin(a) * (r - (i % 3 === 0 ? 3.5 : 2)))
                                        ctx.lineTo(cx + Math.cos(a) * r, cy + Math.sin(a) * r)
                                        ctx.stroke()
                                    }
                                    const ha = ((root.now.getHours() % 12) + root.now.getMinutes() / 60) * Math.PI / 6 - Math.PI / 2
                                    const ma = (root.now.getMinutes() + root.now.getSeconds() / 60) * Math.PI / 30 - Math.PI / 2
                                    const sa = root.now.getSeconds() * Math.PI / 30 - Math.PI / 2
                                    ctx.strokeStyle = Theme.fg
                                    ctx.lineWidth = 1.8
                                    ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(cx + Math.cos(ha) * r * 0.52, cy + Math.sin(ha) * r * 0.52); ctx.stroke()
                                    ctx.strokeStyle = Theme.amber
                                    ctx.lineWidth = 1.3
                                    ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(cx + Math.cos(ma) * r * 0.76, cy + Math.sin(ma) * r * 0.76); ctx.stroke()
                                    ctx.strokeStyle = Theme.accent
                                    ctx.lineWidth = 0.9
                                    ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(cx + Math.cos(sa) * r * 0.84, cy + Math.sin(sa) * r * 0.84); ctx.stroke()
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Text {
                                        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                                        textFormat: Text.PlainText
                                        text: Qt.formatDateTime(root.now, "HH:mm")
                                        color: Theme.fg
                                        font.family: Theme.fontDisplay
                                        font.pixelSize: Theme.fontLarge + 4
                                        font.bold: true
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        textFormat: Text.PlainText
                                        text: "\u00B7  " + (Avatar.name || Quickshell.env("USER") || "Salon")
                                        color: Theme.amber
                                        font.family: Theme.fontDisplay
                                        font.pixelSize: Theme.fontNormal + 1
                                        elide: Text.ElideRight
                                    }
                                }
                                Text {
                                    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                                    Layout.fillWidth: true
                                    textFormat: Text.PlainText
                                    text: Qt.formatDateTime(root.now, "dddd, d MMMM")
                                        + (SysMon.uptime > 0 ? "  \u00B7  up " + SysMon.fmtUptime(SysMon.uptime) : "")
                                    color: Theme.fgDim
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSmall
                                    elide: Text.ElideRight
                                }
                            }

                            AvatarDisc {
                                size: Theme.px(52)
                                interactive: true
                                Accessible.name: "Choose account picture"
                                onClicked: Avatar.pick()
                            }
                            Btn { flat: true; label: Theme.g(0xF0493); fontSize: 15; Accessible.name: "Settings"; onClicked: { Panels.setOpen("cfg", true); Ui.closeSidebar() } }
                            Btn { flat: true; label: Theme.gClose; fontSize: 15; Accessible.name: "Close"; onClicked: Ui.closeSidebar() }
                        }
                    }

                    // ------------------------------------------------ 2. Quick Wonderland Variant Switcher
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Repeater {
                            model: [
                                { name: "WONDERLAND", title: "Wonderland" },
                                { name: "TEA PARTY", title: "Tea Party" },
                                { name: "RED COURT", title: "Red Court" }
                            ]
                            Rectangle {
                                id: varChip
                                required property var modelData
                                readonly property bool current: Config.presetName === modelData.name
                                Layout.fillWidth: true
                                Layout.preferredHeight: Theme.px(28)
                                radius: height / 2
                                color: current ? Qt.alpha(Theme.accent, 0.24) : varMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                                border.width: 1
                                border.color: current ? Theme.accent : Qt.alpha(Theme.amber, 0.3)

                                Text {
                                    anchors.centerIn: parent
                                    textFormat: Text.PlainText
                                    text: varChip.modelData.title
                                    color: varChip.current ? Theme.fg : Theme.fgDim
                                    font.family: Theme.fontDisplay
                                    font.pixelSize: Theme.fontSmall
                                    font.bold: varChip.current
                                }
                                MouseArea {
                                    id: varMouse
                                    anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        const p = Settings.presetByName(varChip.modelData.name)
                                        if (p && !varChip.current) Settings.applyPreset(p)
                                    }
                                }
                            }
                        }
                        Rectangle {
                            Layout.preferredWidth: Theme.px(32)
                            Layout.preferredHeight: Theme.px(28)
                            radius: height / 2
                            color: wallMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                            border.width: 1
                            border.color: Qt.alpha(Theme.amber, 0.3)
                            Text { anchors.centerIn: parent; text: "󰸉"; color: Theme.amber; font.family: Theme.font; font.pixelSize: 13 }
                            MouseArea {
                                id: wallMouse
                                anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                onClicked: Wallpaper.random()
                            }
                        }
                    }

                    // ------------------------------------------------ 3. Gilded Mirror Quick-Toggle Cards
                    GridLayout {
                        Layout.fillWidth: true
                        visible: ControlLayout.shown("quick")
                        columns: 2
                        columnSpacing: 8
                        rowSpacing: 8

                        Repeater {
                            model: QuickToggles.visibleIds
                            Rectangle {
                                id: qCard
                                required property string modelData
                                required property int index
                                // an odd one out at the end takes the whole row instead of leaving a hole beside it
                                Layout.columnSpan: index === QuickToggles.visibleIds.length - 1 && index % 2 === 0 ? 2 : 1
                                readonly property bool active: root.quickActive(modelData)
                                readonly property bool avail: root.quickEnabled(modelData)
                                Layout.fillWidth: true
                                Layout.preferredHeight: root.shortScreen ? Theme.px(48) : Theme.px(56)
                                radius: Math.min(Theme.radius, Theme.px(11))
                                opacity: avail ? 1.0 : 0.45
                                color: active ? Qt.alpha(Theme.accent, 0.20) : qMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                                border.width: active ? 2 : 1
                                border.color: active ? Theme.accent : Qt.alpha(Theme.amber, qMouse.containsMouse ? 0.55 : 0.25)

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    spacing: 10

                                    Rectangle {
                                        Layout.preferredWidth: Theme.px(30)
                                        Layout.preferredHeight: Theme.px(30)
                                        radius: width / 2
                                        color: qCard.active ? Theme.accent : Qt.alpha(Theme.amber, 0.14)
                                        border.width: 1
                                        border.color: qCard.active ? Theme.amber : Qt.alpha(Theme.amber, 0.35)
                                        Text {
                                            anchors.centerIn: parent
                                            textFormat: Text.PlainText
                                            text: root.quickGlyph(qCard.modelData)
                                            color: qCard.active ? Theme.onAccent : Theme.amber
                                            font.family: Theme.font
                                            font.pixelSize: 14
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Text {
                                            Layout.fillWidth: true
                                            textFormat: Text.PlainText
                                            text: root.quickLabel(qCard.modelData)
                                            color: Theme.fg
                                            font.family: Theme.fontDisplay
                                            font.pixelSize: Theme.fontNormal
                                            font.weight: qCard.active ? Font.Bold : Font.DemiBold
                                            elide: Text.ElideRight
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            textFormat: Text.PlainText
                                            text: root.quickState(qCard.modelData)
                                            color: qCard.active ? Theme.accent : Theme.fgDim
                                            font.family: Theme.font
                                            font.pixelSize: Math.max(10, Theme.fontSmall - 1)
                                            elide: Text.ElideRight
                                        }
                                    }
                                }

                                MouseArea {
                                    id: qMouse
                                    anchors.fill: parent
                                    enabled: qCard.avail
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.triggerQuick(qCard.modelData)
                                }
                            }
                        }
                    }

                    ReminderBox {
                        id: reminders
                        Layout.fillWidth: true
                        visible: ControlLayout.shown("reminders") && (open || Reminders.count > 0)
                    }

                    Loader {
                        Layout.fillWidth: true
                        Layout.preferredHeight: item ? item.implicitHeight : 0
                        visible: ControlLayout.shown("power")
                        source: "PowerModes.qml"
                        onLoaded: item.salon = true
                    }

                    // ------------------------------------------------ 4. Sound & Brightness Sliders
                    Rectangle {
                        Layout.fillWidth: true
                        visible: ControlLayout.shown("sliders")
                        implicitHeight: sliderCol.implicitHeight + 20
                        radius: Math.min(Theme.radius, Theme.px(12))
                        color: Theme.bgAlt
                        border.width: 1
                        border.color: Qt.alpha(Theme.amber, 0.32)

                        ColumnLayout {
                            id: sliderCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 8
                            PillSlider {
                                Layout.fillWidth: true
                                label: "Volume"
                                glyph: Audio.muted || Audio.volume <= 0 ? Theme.g(0xF0581) : Audio.volume < 0.5 ? Theme.g(0xF0580) : Theme.g(0xF057E)
                                value: Audio.volume
                                muted: Audio.muted
                                onMoved: v => Audio.setVolume(v)
                                onGlyphClicked: Audio.toggleMute()
                            }
                            PillSlider {
                                Layout.fillWidth: true
                                visible: Display.brightnessAvailable
                                label: "Brightness"
                                glyph: Theme.g(0xF00E0)
                                value: Display.brightness
                                onMoved: v => Display.setBrightness(v)
                            }
                        }
                    }

                    TodayDuties { Layout.fillWidth: true }      // today's open tasks and habits (STRATA)

                    // ------------------------------------------------ 5. Media Card
                    MediaCard {
                        Layout.fillWidth: true
                        visible: ControlLayout.shown("media") && Media.hasTrack
                        fullTitle: true
                    }

                    // ------------------------------------------------ 6. Pocket-Watch Circular Resource Dials
                    Rectangle {
                        Layout.fillWidth: true
                        visible: ControlLayout.shown("resources")
                        radius: Math.min(Theme.radius, Theme.px(12))
                        color: Theme.bgAlt
                        border.width: 1
                        border.color: Qt.alpha(Theme.amber, 0.35)
                        implicitHeight: dialsRow.implicitHeight + 22

                        RowLayout {
                            id: dialsRow
                            anchors.fill: parent
                            anchors.margins: 11
                            spacing: 6
                            Item { Layout.fillWidth: true }
                            RingGauge { size: Theme.px(54); value: SysMon.cpu; label: "CPU"; glyph: Theme.g(0xF0EE0) }
                            Item { Layout.fillWidth: true }
                            RingGauge { size: Theme.px(54); value: SysMon.mem; label: "Memory"; glyph: Theme.g(0xF035B); text: SysMon.fmtBytes(SysMon.memUsed) }
                            Item { Layout.fillWidth: true }
                            RingGauge { size: Theme.px(54); value: SysMon.disk; label: "Disk"; glyph: Theme.g(0xF02CA) }
                            Item { Layout.fillWidth: true; visible: SysMon.temp > 0 }
                            RingGauge { size: Theme.px(54); visible: SysMon.temp > 0; value: SysMon.temp / 100; label: "Temp"; glyph: Theme.g(0xF050F); text: Math.round(SysMon.temp) + "\u00B0" }
                            Item { Layout.fillWidth: true }
                        }
                    }

                    // ------------------------------------------------ 7. Upcoming Calendar Events
                    Rectangle {
                        id: lgAgenda
                        Layout.fillWidth: true
                        readonly property var next: { Agenda.events; return Agenda.upcoming(3) }
                        visible: ControlLayout.shown("agenda") && next.length > 0
                        radius: Math.min(Theme.radius, Theme.px(12))
                        color: Theme.bgAlt
                        border.width: 1
                        border.color: Qt.alpha(Theme.amber, 0.32)
                        implicitHeight: agCol.implicitHeight + 22

                        Column {
                            id: agCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 11
                            spacing: 6
                            Text {
                                text: "Upcoming Appointments"
                                color: Theme.amber
                                font.family: Theme.fontDisplay
                                font.pixelSize: Theme.fontNormal
                                font.bold: true
                            }
                            Repeater {
                                model: lgAgenda.next
                                Row {
                                    required property var modelData
                                    width: agCol.width
                                    spacing: 8
                                    Rectangle { width: 3; height: evItem.implicitHeight; radius: 1.5; color: Theme.accent }
                                    Column {
                                        id: evItem
                                        width: parent.width - 11
                                        Txt { width: parent.width; text: modelData.title; elide: Text.ElideRight; font.bold: true }
                                        Txt {
                                            width: parent.width
                                            text: Agenda.when(modelData) + (modelData.location !== "" ? "  \u00B7  " + modelData.location : "")
                                            color: Theme.fgDim
                                            font.pixelSize: Theme.fontSmall
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // ------------------------------------------------ 8. Notification Mirror History
                    RowLayout {
                        Layout.fillWidth: true
                        visible: ControlLayout.shown("notifications")
                        spacing: 8
                        Text {
                            text: "Reflections & Notices"
                            color: Theme.fg
                            font.family: Theme.fontDisplay
                            font.pixelSize: Theme.fontNormal + 1
                            font.bold: true
                        }
                        Rectangle {
                            visible: Notifs.history.length > 0
                            implicitWidth: Math.max(implicitHeight, nCount.implicitWidth + 12)
                            implicitHeight: Theme.px(20)
                            radius: height / 2
                            color: Qt.alpha(Theme.accent, 0.2)
                            border.width: 1
                            border.color: Theme.accent
                            Text {
                                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                                id: nCount
                                anchors.centerIn: parent
                                textFormat: Text.PlainText
                                text: Notifs.history.length
                                color: Theme.fg
                                font.family: Theme.font
                                font.pixelSize: 11
                                font.bold: true
                            }
                        }
                        Item { Layout.fillWidth: true }
                        Btn {
                            visible: Notifs.history.length > 0
                            flat: true
                            label: "Clear all"
                            onClicked: Notifs.clearAll()
                        }
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: count > 0 ? Theme.px(140) : Theme.px(88)
                        visible: ControlLayout.shown("notifications")
                        clip: true
                        spacing: 6
                        model: ScriptModel { values: Notifs.groupKeys }
                        delegate: NotificationGroup {
                            required property string modelData
                            width: ListView.view.width
                            groupKey: modelData
                        }

                        Column {
                            anchors.centerIn: parent
                            visible: parent.count === 0
                            spacing: 4
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "\u2666"
                                color: Theme.amber
                                font.family: Theme.fontDisplay
                                font.pixelSize: 22
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: Notifs.dnd ? "The mirror is hushed" : "All clear through the Looking-Glass"
                                color: Theme.fgDim
                                font.family: Theme.fontDisplay
                                font.pixelSize: Theme.fontNormal
                            }
                        }
                    }

                    // ------------------------------------------------ 9. Session Footer
                    RowLayout {
                        Layout.fillWidth: true
                        visible: ControlLayout.shown("session")
                        spacing: 6
                        Btn { Layout.fillWidth: true; label: Theme.gLock; fontSize: 16; Accessible.name: "Lock"; onClicked: Compositor.lock() }
                        Btn { Layout.fillWidth: true; label: Theme.gSleep; fontSize: 16; confirm: true; Accessible.name: "Suspend"; onClicked: Quickshell.execDetached(["systemctl", "suspend"]) }
                        Btn { Layout.fillWidth: true; visible: Compositor.canHibernate; label: "\u23FE"; fontSize: 16; confirm: true; Accessible.name: "Hibernate"; onClicked: Compositor.hibernate() }
                        Btn { Layout.fillWidth: true; label: Theme.gLogout; fontSize: 16; confirm: true; danger: true; Accessible.name: "Log out"; onClicked: Compositor.logout() }
                        Btn { Layout.fillWidth: true; label: Theme.gRestart; fontSize: 16; confirm: true; danger: true; Accessible.name: "Restart"; onClicked: Quickshell.execDetached(["systemctl", "reboot"]) }
                        Btn { Layout.fillWidth: true; label: Theme.gPower; fontSize: 16; confirm: true; danger: true; Accessible.name: "Power off"; onClicked: Quickshell.execDetached(["systemctl", "poweroff"]) }
                    }
                }
            }

            Crt { anchors.fill: parent; z: 50; running: root.visible }
        }
    }
}
