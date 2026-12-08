// LookingGlassLauncher.qml — dedicated surrealist application & command salon for LOOKING GLASS, TEA PARTY and RED COURT
// (ROADMAP 51, 54): gilded double-rimmed mirror cards, live ticking pocket-watch dial, playing-card suit tabs (♠ ♥ ♦ ♣),
// curio-cabinet side inspector, full search/calculator/command/clipboard/LOCKET/NOX styling, and 2D keyboard navigation.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

Item {
    id: root
    required property var launcher

    property int suitTab: 0                         // 0: ♠ All, 1: ♥ Court (Favorites), 2: ♦ Parlours (Categories), 3: ♣ Mirrors (Windows & Panels)
    property string activeParlour: ""
    property int gridIndex: 0
    property int tickRev: 0

    readonly property bool searching: launcher.query.trim() !== ""
    readonly property var suits: ["\u2660", "\u2665", "\u2666", "\u2663"]

    Timer {
        interval: 1000
        running: root.visible && Ui.launcher
        repeat: true
        onTriggered: { root.tickRev++; watchCanvas.requestPaint() }
    }

    onVisibleChanged: if (visible) {
        if (activeParlour === "" && launcher.categoryGroups.length > 0)
            activeParlour = launcher.categoryGroups[0].label
        watchCanvas.requestPaint()
    }

    readonly property var mirrorEntries: {
        const wins = (Windows.windows || []).map((w, idx) => {
            const entry = DesktopEntries.byId(w.cls) || DesktopEntries.heuristicLookup(w.cls)
            return {
                itemKind: "window",
                id: "win:" + idx,
                winId: w.id,
                cls: w.cls,
                name: String((w.id && w.id.title) || (entry && entry.name) || w.cls || "Window"),
                subtitle: (entry ? entry.name : w.cls) + (Windows.isMinimized(w.id) ? " · minimised" : " · open mirror"),
                icon: entry ? entry.icon : w.cls,
                comment: "Active desktop window (" + w.cls + "). Press Enter to step through to this window."
            }
        })
        const pans = (Panels.ordered || []).map(p => ({
            itemKind: "panel",
            id: "panel:" + p.key,
            panelKey: p.key,
            name: p.title,
            subtitle: p.tag + " · shell salon",
            icon: p.icon || "",
            comment: p.about || "Built-in desktop panel."
        }))
        return wins.concat(pans)
    }

    readonly property var homeItems: {
        if (suitTab === 1) {
            const favs = launcher.pinnedApps
            return (favs.length > 0 ? favs : launcher.apps.slice(0, 12)).map(a => Object.assign({ itemKind: "app" }, a))
        }
        if (suitTab === 2) {
            const cat = activeParlour !== "" ? activeParlour : (launcher.categoryGroups.length > 0 ? launcher.categoryGroups[0].label : "")
            return launcher.apps.filter(a => launcher.categoryFor(a) === cat).map(a => Object.assign({ itemKind: "app" }, a))
        }
        if (suitTab === 3) return mirrorEntries
        return launcher.apps.map(a => Object.assign({ itemKind: "app" }, a))
    }

    onSuitTabChanged: gridIndex = 0
    onActiveParlourChanged: gridIndex = 0
    onHomeItemsChanged: if (gridIndex >= homeItems.length) gridIndex = Math.max(0, homeItems.length - 1)

    function pinKeyFor(entry) {
        if (!entry || !entry.id) return ""
        const raw = String(entry.id), bare = raw.replace(/\.desktop$/, "")
        if (Pins.has(raw)) return raw
        if (Pins.has(bare)) return bare
        return raw
    }
    function isPinned(entry) {
        if (!entry || !entry.id) return false
        const raw = String(entry.id), bare = raw.replace(/\.desktop$/, "")
        return Pins.has(raw) || Pins.has(bare)
    }
    function openWindowsFor(entry) {
        if (!entry || !entry.id) return []
        const bare = String(entry.id).replace(/\.desktop$/, "").toLowerCase()
        const tail = bare.split(".").pop()
        return (Windows.windows || []).filter(w => {
            const c = String(w.cls || "").toLowerCase()
            return c === bare || c === tail || c.split(".").pop() === tail
        })
    }

    function suitFor(idx) { return suits[idx % 4] }
    function suitColor(idx) { return (idx % 4 === 1 || idx % 4 === 2) ? Theme.critical : Theme.amber }

    readonly property var inspected: {
        if (searching) {
            const r = launcher.results[launcher.current]
            if (!r) return null
            if (r.kind === "app" && r.entry)
                return { kind: "app", name: r.name, subtitle: r.entry.genericName || launcher.categoryFor(r.entry),
                         comment: r.entry.comment || "Application", icon: r.entry.icon, cls: r.entry.id, entry: r.entry, raw: r }
            if (r.kind === "calc")
                return { kind: "calc", name: "= " + r.value, subtitle: "Looking-Glass Reckoner",
                         comment: "Press Enter to copy this result to the clipboard.", icon: "", cls: "", raw: r }
            if (r.kind === "path")
                return { kind: "path", name: r.name, subtitle: r.path,
                         comment: "Press Enter to open in your file manager, or Ctrl+Space for Quick Look.", icon: "folder", cls: "", path: r.path.replace(/^~/, Quickshell.env("HOME") || "~"), raw: r }
            if (r.kind === "window")
                return { kind: "window", name: r.name, subtitle: "Open window",
                         comment: "Press Enter to bring this window into focus.", icon: r.cls || "", cls: r.cls || "", winId: r.id, raw: r }
            if (r.kind === "palette")
                return { kind: "palette", name: ">" + r.name, subtitle: r.entry && r.entry.tty ? "Admin shell command" : "Desktop command",
                         comment: (r.entry && r.entry.desc) || "", icon: "", cls: "", raw: r }
            if (r.kind === "clip")
                return { kind: "clip", name: "Clipboard Echo", subtitle: "Saved snippet",
                         comment: r.name, icon: "", cls: "", raw: r }
            return { kind: r.kind, name: r.name || launcher.query, subtitle: r.kind.toUpperCase(),
                     comment: "Press Enter to invoke.", icon: "", cls: "", raw: r }
        }
        const h = homeItems[gridIndex]
        if (!h) return null
        if (h.itemKind === "app")
            return { kind: "app", name: h.name, subtitle: h.genericName || launcher.categoryFor(h),
                     comment: h.comment || "Press Enter to step through into " + h.name + ".", icon: h.icon, cls: h.id, entry: h }
        if (h.itemKind === "window")
            return { kind: "window", name: h.name, subtitle: h.subtitle, comment: h.comment, icon: h.icon, cls: h.cls, winId: h.winId }
        if (h.itemKind === "panel")
            return { kind: "panel", name: h.name, subtitle: h.subtitle, comment: h.comment, icon: h.icon, cls: "", panelKey: h.panelKey }
        return null
    }

    function activateHome(idx) {
        const h = homeItems[idx]
        if (!h) return
        if (h.itemKind === "app") launcher.launchApp(h)
        else if (h.itemKind === "window") { Ui.launcher = false; Windows.activate(h.winId) }
        else if (h.itemKind === "panel") { Ui.launcher = false; Panels.toggle(h.panelKey) }
    }

    function handle(key) {
        if (searching) {
            if (key === Qt.Key_Down) {
                launcher.current = Math.min(Math.max(0, launcher.results.length - 1), launcher.current + 1)
                return true
            }
            if (key === Qt.Key_Up) {
                launcher.current = Math.max(0, launcher.current - 1)
                return true
            }
            if (key === Qt.Key_Return || key === Qt.Key_Enter) {
                Sounds.play("enter")
                launcher.accept(launcher.current)
                return true
            }
            return false
        }
        if (key === Qt.Key_Tab) {
            suitTab = (suitTab + 1) % 4
            return true
        }
        if (key === Qt.Key_Backtab) {
            suitTab = (suitTab + 3) % 4
            return true
        }
        if (suitTab === 2 && (key === Qt.Key_PageDown || key === Qt.Key_PageUp)) {
            const cats = launcher.categoryGroups
            if (cats.length > 0) {
                let ci = cats.findIndex(c => c.label === activeParlour)
                ci = key === Qt.Key_PageDown ? Math.min(cats.length - 1, ci + 1) : Math.max(0, ci - 1)
                activeParlour = cats[ci].label
            }
            return true
        }
        const cols = Math.max(1, cardGrid.cols)
        const n = homeItems.length
        if (n === 0) return false
        if (key === Qt.Key_Right) { gridIndex = Math.min(n - 1, gridIndex + 1); return true }
        if (key === Qt.Key_Left) { gridIndex = Math.max(0, gridIndex - 1); return true }
        if (key === Qt.Key_Down) { gridIndex = Math.min(n - 1, gridIndex + cols); return true }
        if (key === Qt.Key_Up) { gridIndex = Math.max(0, gridIndex - cols); return true }
        if (key === Qt.Key_Return || key === Qt.Key_Enter) {
            Sounds.play("enter")
            activateHome(gridIndex)
            return true
        }
        return false
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        // ---------------------------------------------------- Pocket-Watch & Playing-Card Suit Salon Bar
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Theme.px(44)
            radius: Math.min(Theme.radius, Theme.px(10))
            color: Theme.bgAlt
            border.width: 1
            border.color: Qt.alpha(Theme.amber, 0.45)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8

                // Live ticking brass pocket-watch dial
                Canvas {
                    id: watchCanvas
                    Layout.preferredWidth: Theme.px(30)
                    Layout.preferredHeight: Theme.px(30)
                    onPaint: {
                        const unusedTick = root.tickRev
                        void unusedTick
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        const cx = width / 2, cy = height / 2 + 1, r = Math.min(width, height) * 0.38
                        ctx.strokeStyle = Theme.amber
                        ctx.lineWidth = 1.4
                        ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.stroke()
                        // Watch crown
                        ctx.beginPath(); ctx.arc(cx, cy - r - 2.5, 2, 0, Math.PI * 2); ctx.stroke()
                        for (let i = 0; i < 12; i++) {
                            const a = i * Math.PI / 6
                            ctx.beginPath()
                            ctx.moveTo(cx + Math.cos(a) * (r - 2.2), cy + Math.sin(a) * (r - 2.2))
                            ctx.lineTo(cx + Math.cos(a) * r, cy + Math.sin(a) * r)
                            ctx.stroke()
                        }
                        const now = new Date()
                        const ha = ((now.getHours() % 12) + now.getMinutes() / 60) * Math.PI / 6 - Math.PI / 2
                        const ma = (now.getMinutes() + now.getSeconds() / 60) * Math.PI / 30 - Math.PI / 2
                        ctx.strokeStyle = Theme.fg
                        ctx.lineWidth = 1.6
                        ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(cx + Math.cos(ha) * r * 0.52, cy + Math.sin(ha) * r * 0.52); ctx.stroke()
                        ctx.strokeStyle = Theme.accent
                        ctx.lineWidth = 1.2
                        ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(cx + Math.cos(ma) * r * 0.76, cy + Math.sin(ma) * r * 0.76); ctx.stroke()
                    }
                }

                // Suit Tabs (♠ Salon, ♥ Court, ♦ Parlours, ♣ Mirrors)
                Repeater {
                    model: [
                        { idx: 0, suit: "\u2660", title: "Salon", count: root.launcher.apps.length, crimson: false },
                        { idx: 1, suit: "\u2665", title: "Court", count: root.launcher.pinnedApps.length, crimson: true },
                        { idx: 2, suit: "\u2666", title: "Parlours", count: root.launcher.categoryGroups.length, crimson: true },
                        { idx: 3, suit: "\u2663", title: "Mirrors", count: root.mirrorEntries.length, crimson: false }
                    ]
                    Rectangle {
                        id: suitBtn
                        required property var modelData
                        readonly property bool active: !root.searching && root.suitTab === modelData.idx
                        Layout.preferredHeight: Theme.px(30)
                        Layout.preferredWidth: suitRow.implicitWidth + 18
                        radius: Math.min(Theme.radius, Theme.px(8))
                        color: active ? Theme.accent : suitMouse.containsMouse ? Theme.bgRaised : "transparent"
                        border.width: active ? 1 : 0
                        border.color: Theme.amber

                        Row {
                            id: suitRow
                            anchors.centerIn: parent
                            spacing: 5
                            Text {
                                text: suitBtn.modelData.suit
                                color: suitBtn.active ? Theme.onAccent : (suitBtn.modelData.crimson ? Theme.critical : Theme.amber)
                                font.family: Theme.fontDisplay
                                font.pixelSize: Theme.fontNormal + 2
                                font.bold: true
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: suitBtn.modelData.title
                                color: suitBtn.active ? Theme.onAccent : Theme.fg
                                font.family: Theme.fontDisplay
                                font.pixelSize: Theme.fontNormal
                                font.bold: suitBtn.active
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: suitBtn.modelData.count
                                color: suitBtn.active ? Qt.alpha(Theme.onAccent, 0.8) : Theme.fgFaint
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSmall - 1
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                        MouseArea {
                            id: suitMouse
                            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (root.searching) root.launcher.inputField.text = ""
                                root.suitTab = suitBtn.modelData.idx
                                root.launcher.inputField.forceActiveFocus()
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                // Quick mode sigils (> spells, ; echoes, * keys, ? NOX)
                Repeater {
                    model: [
                        { p: ">", tip: "Commands" },
                        { p: ";", tip: "Clipboard" },
                        { p: "*", tip: "LOCKET" },
                        { p: "?", tip: "NOX" }
                    ]
                    Rectangle {
                        id: sigilBtn
                        required property var modelData
                        readonly property bool on: root.launcher.query.startsWith(modelData.p)
                        Layout.preferredWidth: Theme.px(26)
                        Layout.preferredHeight: Theme.px(26)
                        radius: width / 2
                        color: on ? Theme.amber : sigMouse.containsMouse ? Theme.bgRaised : Theme.surface
                        border.width: 1
                        border.color: on ? Theme.amber : Theme.lineDim
                        Text {
                            anchors.centerIn: parent
                            text: sigilBtn.modelData.p
                            color: sigilBtn.on ? Theme.bg : Theme.amber
                            font.family: Theme.terminalFont
                            font.pixelSize: Theme.fontSmall
                            font.bold: true
                        }
                        MouseArea {
                            id: sigMouse
                            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.launcher.inputField.text = sigilBtn.on ? "" : sigilBtn.modelData.p
                                root.launcher.inputField.cursorPosition = root.launcher.inputField.text.length
                                root.launcher.inputField.forceActiveFocus()
                            }
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------- Category Ribbon when ♦ Parlours is active
        Flickable {
            visible: !root.searching && root.suitTab === 2
            Layout.fillWidth: true
            implicitHeight: Theme.px(30)
            contentWidth: parlourRow.implicitWidth
            contentHeight: height
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Row {
                id: parlourRow
                height: parent.height
                spacing: 6
                Repeater {
                    model: root.launcher.categoryGroups
                    Rectangle {
                        id: pChip
                        required property var modelData
                        readonly property bool chosen: root.activeParlour === modelData.label
                        width: pLbl.implicitWidth + 18
                        height: parent.height
                        radius: height / 2
                        color: chosen ? Qt.alpha(Theme.accent, 0.24) : pMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                        border.width: 1
                        border.color: chosen ? Theme.accent : Theme.lineDim
                        Text {
                            id: pLbl
                            anchors.centerIn: parent
                            text: "\u2666 " + Theme.say(pChip.modelData.label) + " (" + pChip.modelData.count + ")"
                            color: pChip.chosen ? Theme.accent : Theme.fgDim
                            font.family: Theme.fontDisplay
                            font.pixelSize: Theme.fontSmall
                            font.bold: pChip.chosen
                        }
                        MouseArea {
                            id: pMouse
                            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            onClicked: { root.activeParlour = pChip.modelData.label; root.launcher.inputField.forceActiveFocus() }
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------- Split Stage: Playing-Card Deck / Search Cards + Curio Mirror Preview
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.gap

            // Left/Centre Stage
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                // A. Home Tarot / Playing-Card Application Deck
                GridView {
                    id: cardGrid
                    anchors.fill: parent
                    visible: !root.searching
                    clip: true
                    model: root.homeItems
                    readonly property int minCardW: Theme.px(134)
                    readonly property int cols: Math.max(2, Math.floor(width / minCardW))
                    cellWidth: Math.floor(width / cols)
                    cellHeight: Theme.px(124)
                    currentIndex: root.gridIndex
                    highlightMoveDuration: 0
                    onCurrentIndexChanged: positionViewAtIndex(currentIndex, GridView.Contain)

                    delegate: Item {
                        id: cardSlot
                        required property var modelData
                        required property int index
                        readonly property bool sel: index === root.gridIndex
                        width: cardGrid.cellWidth
                        height: cardGrid.cellHeight

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 4
                            radius: Math.min(Theme.radius, Theme.px(10))
                            color: cardSlot.sel ? Qt.alpha(Theme.accent, 0.20) : cardMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                            border.width: cardSlot.sel ? 2 : 1
                            border.color: cardSlot.sel ? Theme.accent : Qt.alpha(Theme.amber, cardMouse.containsMouse ? 0.55 : 0.22)

                            // Inner gilded mirror hairline
                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 3
                                radius: Math.max(0, parent.radius - 3)
                                color: "transparent"
                                border.width: 1
                                border.color: cardSlot.sel ? Qt.alpha(Theme.amber, 0.55) : Qt.alpha(Theme.line, 0.35)
                            }

                            // Top-left & bottom-right playing-card suit pips
                            Text {
                                x: 7; y: 4
                                text: root.suitFor(cardSlot.index)
                                color: cardSlot.sel ? Theme.accent : root.suitColor(cardSlot.index)
                                font.family: Theme.fontDisplay
                                font.pixelSize: Theme.fontSmall
                            }
                            Text {
                                anchors.right: parent.right; anchors.bottom: parent.bottom
                                anchors.rightMargin: 7; anchors.bottomMargin: 4
                                rotation: 180
                                text: root.suitFor(cardSlot.index)
                                color: cardSlot.sel ? Theme.accent : root.suitColor(cardSlot.index)
                                font.family: Theme.fontDisplay
                                font.pixelSize: Theme.fontSmall
                            }

                            Column {
                                anchors.centerIn: parent
                                width: parent.width - 18
                                spacing: 6
                                AppIcon {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: Theme.px(44); height: Theme.px(44)
                                    source: root.launcher.iconPathFor(cardSlot.modelData.icon, cardSlot.modelData.id || cardSlot.modelData.cls || "")
                                    fallbackText: cardSlot.modelData.name
                                    ink: Theme.fg
                                }
                                Text {
                                    width: parent.width
                                    text: cardSlot.modelData.name
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    color: Theme.fg
                                    font.family: Theme.fontDisplay
                                    font.pixelSize: Theme.fontNormal
                                    font.weight: cardSlot.sel ? Font.Bold : Font.Medium
                                }
                            }

                            MouseArea {
                                id: cardMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                cursorShape: Qt.PointingHandCursor
                                onEntered: root.gridIndex = cardSlot.index
                                onClicked: ev => {
                                    root.gridIndex = cardSlot.index
                                    if (ev.button === Qt.RightButton && cardSlot.modelData.itemKind === "app") {
                                        Pins.toggle(root.pinKeyFor(cardSlot.modelData))
                                    } else {
                                        root.activateHome(cardSlot.index)
                                    }
                                }
                            }
                        }
                    }
                }

                // B. Surrealist Search & Command Result Cards (carries LOOKING GLASS look through search & keyboard selection!)
                ListView {
                    id: searchCards
                    anchors.fill: parent
                    visible: root.searching
                    clip: true
                    spacing: 5
                    model: root.launcher.results
                    currentIndex: root.launcher.current
                    highlightMoveDuration: 0
                    onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

                    delegate: Rectangle {
                        id: sRow
                        required property var modelData
                        required property int index
                        readonly property bool sel: index === root.launcher.current
                        width: ListView.view.width
                        height: Theme.px(44)
                        radius: Math.min(Theme.radius, Theme.px(10))
                        color: sel ? Qt.alpha(Theme.accent, 0.24) : sMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                        border.width: sel ? 2 : 1
                        border.color: sel ? Theme.accent : Qt.alpha(Theme.amber, 0.25)

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10; anchors.rightMargin: 10
                            spacing: 10

                            Text {
                                text: root.suitFor(sRow.index)
                                color: sRow.sel ? Theme.accent : root.suitColor(sRow.index)
                                font.family: Theme.fontDisplay
                                font.pixelSize: Theme.fontNormal
                            }

                            AppIcon {
                                visible: sRow.modelData.kind === "app"
                                Layout.preferredWidth: Theme.px(28)
                                Layout.preferredHeight: Theme.px(28)
                                source: sRow.modelData.kind === "app" ? root.launcher.iconPathFor(sRow.modelData.entry.icon, sRow.modelData.entry.id) : ""
                                fallbackText: sRow.modelData.kind === "app" ? sRow.modelData.name : ""
                                ink: Theme.fg
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Text {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    text: sRow.modelData.kind === "palette"
                                        ? ">" + sRow.modelData.name + (sRow.modelData.entry.arg ? " ‹" + sRow.modelData.entry.arg + "›" : "")
                                        : sRow.modelData.kind === "cmd" ? "$ " + sRow.modelData.cmd
                                        : sRow.modelData.name
                                    color: Theme.fg
                                    font.family: sRow.modelData.kind === "calc" || sRow.modelData.kind === "cmd" ? Theme.terminalFont : Theme.fontDisplay
                                    font.pixelSize: Theme.fontNormal + 1
                                    font.bold: sRow.sel
                                }
                                Text {
                                    Layout.fillWidth: true
                                    visible: text !== ""
                                    elide: Text.ElideRight
                                    text: sRow.modelData.kind === "app" ? (sRow.modelData.entry.genericName || sRow.modelData.entry.comment || "")
                                        : sRow.modelData.kind === "palette" ? sRow.modelData.entry.desc
                                        : sRow.modelData.kind === "path" ? sRow.modelData.path
                                        : ""
                                    color: Theme.fgDim
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSmall - 1
                                }
                            }

                            Rectangle {
                                visible: sRow.sel
                                Layout.preferredHeight: Theme.px(22)
                                Layout.preferredWidth: enterHint.implicitWidth + 12
                                radius: height / 2
                                color: Theme.accent
                                Text {
                                    id: enterHint
                                    anchors.centerIn: parent
                                    text: "Enter \u21B5"
                                    color: Theme.onAccent
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSmall - 1
                                    font.bold: true
                                }
                            }
                        }

                        MouseArea {
                            id: sMouse
                            anchors.fill: parent; hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            cursorShape: Qt.PointingHandCursor
                            onEntered: root.launcher.current = sRow.index
                            onClicked: ev => {
                                root.launcher.current = sRow.index
                                if (ev.button === Qt.RightButton)
                                    root.launcher.noxMenu(sRow.modelData, sMouse.mapToItem(null, ev.x, ev.y))
                                else
                                    root.launcher.accept(sRow.index)
                            }
                        }
                    }
                }
            }

            // ---------------------------------------------------- Right Curio-Cabinet Mirror Inspector Card
            Rectangle {
                Layout.preferredWidth: Theme.px(236)
                Layout.fillHeight: true
                radius: Math.min(Theme.radius, Theme.px(12))
                color: Theme.bgAlt
                border.width: 1
                border.color: Qt.alpha(Theme.amber, 0.50)

                Rectangle {
                    anchors.fill: parent; anchors.margins: 4
                    radius: Math.max(0, parent.radius - 4)
                    color: "transparent"
                    border.width: 1
                    border.color: Qt.alpha(Theme.accent, 0.32)
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8
                    visible: root.inspected !== null

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "\u2666"; color: Theme.amber; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall }
                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: "LOOKING-GLASS CURIO"
                            color: Theme.amber
                            font.family: Theme.fontDisplay
                            font.pixelSize: Theme.fontSmall - 1
                            font.letterSpacing: 1.1
                            font.bold: true
                        }
                        Text { text: "\u2666"; color: Theme.amber; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Qt.alpha(Theme.amber, 0.25) }

                    Item {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: Theme.px(64)
                        Layout.preferredHeight: Theme.px(64)
                        visible: root.inspected !== null && (root.inspected.icon !== "" || root.inspected.kind === "app")
                        AppIcon {
                            anchors.fill: parent
                            source: root.inspected ? root.launcher.iconPathFor(root.inspected.icon, root.inspected.cls) : ""
                            fallbackText: root.inspected ? root.inspected.name : ""
                            ink: Theme.fg
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        text: root.inspected ? root.inspected.name : ""
                        color: Theme.fg
                        font.family: Theme.fontDisplay
                        font.pixelSize: Theme.fontLarge
                        font.bold: true
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        visible: text !== ""
                        text: root.inspected ? String(root.inspected.subtitle || "") : ""
                        color: Theme.accent
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        maximumLineCount: 4
                        elide: Text.ElideRight
                        text: root.inspected ? String(root.inspected.comment || "") : ""
                        color: Theme.fgDim
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Item { Layout.fillHeight: true }

                    // Running windows indicator for apps
                    Btn {
                        readonly property var appWins: root.inspected && root.inspected.entry ? root.openWindowsFor(root.inspected.entry) : []
                        visible: appWins.length > 0
                        Layout.fillWidth: true
                        label: "\u2663 Focus Mirror (" + appWins.length + ")"
                        onClicked: { if (appWins.length > 0) { Ui.launcher = false; Windows.activate(appWins[0].id) } }
                    }

                    // File actions when a path result is highlighted
                    Btn {
                        visible: !!(root.inspected && root.inspected.kind === "path")
                        Layout.fillWidth: true
                        label: "Quick Look (Ctrl+Space)"
                        onClicked: if (root.inspected && root.inspected.path) QuickLook.open(root.inspected.path)
                    }

                    // Pin / Unpin button for apps
                    Btn {
                        visible: !!(root.inspected && root.inspected.entry)
                        Layout.fillWidth: true
                        label: root.inspected && root.inspected.entry && root.isPinned(root.inspected.entry) ? "\u2665 Unpin from Court" : "\u2665 Pin to Court"
                        onClicked: if (root.inspected && root.inspected.entry) Pins.toggle(root.pinKeyFor(root.inspected.entry))
                    }

                    Btn {
                        Layout.fillWidth: true
                        active: true
                        label: "Step Through \u21B5"
                        onClicked: {
                            if (root.searching) root.launcher.accept(root.launcher.current)
                            else root.activateHome(root.gridIndex)
                        }
                    }
                }
            }
        }
    }
}
