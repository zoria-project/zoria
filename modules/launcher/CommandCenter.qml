// CommandCenter.qml — multi-pane power-user launcher (the "deck" style: a three-zone workbench, or with Config.launcherDeckTiles a deck of tiles,
// ROADMAP 54): left mode & category rail, centre ranked list or visual bento gallery, and right live Inspector & Action pane
// (running app windows with focus/close, file Quick Look / NOX / LOCKET / RAVEN actions, hex/bin calculator conversions, vitals).
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import "keep.js" as Keep

Item {
    id: root
    required property var launcher
    property var pointer: ({})                       // where the mouse lies (keep.js)
    property bool atelier: false                    // false: the workbench, true: the results as tiles (Config.launcherDeckTiles)

    property string mode: "all"                     // "all" | "favs" | "windows" | "panels" | "cat:<LABEL>"
    property int selectedIdx: 0
    readonly property bool searching: launcher.query.trim() !== ""

    readonly property var navModes: {
        const base = [
            { key: "all", label: "All Apps", count: launcher.apps.length, glyph: Theme.gApps },
            { key: "favs", label: "Pinned", count: launcher.pinnedApps.length, glyph: Theme.g(0xF04CE) },
            { key: "windows", label: "Windows", count: (Windows.windows || []).length, glyph: Theme.gOverview },
            { key: "panels", label: "Panels", count: (Panels.ordered || []).length, glyph: Theme.gControl }
        ]
        const cats = launcher.categoryGroups.map(g => ({
            key: "cat:" + g.label,
            label: Theme.say(g.label),
            count: g.count,
            glyph: launcher.categoryGlyph(g.label)
        }))
        return base.concat(cats)
    }

    readonly property var browseItems: {
        if (mode === "favs") return launcher.pinnedApps.map(a => ({ bKind: "app", entry: a, name: a.name, subtitle: a.genericName || launcher.categoryFor(a), icon: a.icon, cls: a.id }))
        if (mode === "windows") {
            return (Windows.windows || []).map(w => {
                const e = DesktopEntries.byId(w.cls) || DesktopEntries.heuristicLookup(w.cls)
                return { bKind: "window", winId: w.id, cls: w.cls, entry: e,
                         name: String((w.id && w.id.title) || (e && e.name) || w.cls || "Window"),
                         subtitle: (e ? e.name : w.cls) + (Windows.isMinimized(w.id) ? " · minimised" : " · active"),
                         icon: e ? e.icon : w.cls }
            })
        }
        if (mode === "panels") {
            return (Panels.list || []).map(p => ({
                bKind: "panel", panelKey: p.key, name: p.label, subtitle: p.alias + (Panels.isOpen(p.key) ? " · open" : ""), comment: p.desc, icon: p.icon || "", cls: ""
            }))
        }
        if (mode.indexOf("cat:") === 0) {
            const cat = mode.slice(4)
            return launcher.apps.filter(a => launcher.categoryFor(a) === cat)
                .map(a => ({ bKind: "app", entry: a, name: a.name, subtitle: a.genericName || cat, icon: a.icon, cls: a.id }))
        }
        return launcher.apps.map(a => ({ bKind: "app", entry: a, name: a.name, subtitle: a.genericName || launcher.categoryFor(a), icon: a.icon, cls: a.id }))
    }

    onModeChanged: selectedIdx = 0
    onBrowseItemsChanged: if (selectedIdx >= browseItems.length) selectedIdx = Math.max(0, browseItems.length - 1)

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
    function appWindows(entry) { return launcher.appWindows(entry) }

    readonly property var currentInspector: {
        if (searching) {
            const r = launcher.results[launcher.current]
            if (!r) return null
            if (r.kind === "app" && r.entry)
                return { kind: "app", name: r.name, sub: r.entry.genericName || launcher.categoryFor(r.entry),
                         desc: r.entry.comment || r.entry.id, icon: r.entry.icon, cls: r.entry.id, entry: r.entry }
            if (r.kind === "file")
                return { kind: "file", name: r.file.name, sub: r.file.place, desc: r.file.dir ? "Folder" : r.file.program ? "A program: Enter shows it in its folder" : QuickLook.sizeText(r.file.size),
                         icon: r.file.dir ? "folder" : "text-x-generic", cls: "", path: String(r.path) }
            if (r.kind === "path") {
                const full = r.path.replace(/^~/, Quickshell.env("HOME") || "~")
                return { kind: "path", name: r.name, sub: full, desc: "Local filesystem entry", icon: "folder", cls: "", path: full }
            }
            if (r.kind === "calc") {
                const n = Number(r.value)
                const isInt = Number.isFinite(n) && Math.floor(n) === n && Math.abs(n) <= 0xFFFFFFFFFFFF
                const conv = isInt ? ("HEX  0x" + Math.trunc(n).toString(16).toUpperCase()
                                    + "\nOCT  0o" + Math.trunc(n).toString(8)
                                    + "\nBIN  0b" + Math.trunc(n).toString(2)) : "Floating-point evaluation"
                return { kind: "calc", name: r.value, sub: "Calculator Result", desc: conv, icon: "", cls: "", calcValue: String(r.value) }
            }
            if (r.kind === "window")
                return { kind: "window", name: r.name, sub: r.cls || "Window", desc: "Running desktop window", icon: r.cls || "", cls: r.cls || "", winId: r.id }
            if (r.kind === "palette")
                return { kind: "palette", name: ">" + r.name, sub: r.entry && r.entry.tty ? "Admin Shell" : "Shell Action",
                         desc: (r.entry && r.entry.desc) || "", icon: "", cls: "" }
            if (r.kind === "clip")
                return { kind: "clip", name: "Clipboard Entry #" + r.id, sub: "Enter copies to clipboard · Shift+Del removes", desc: r.name, icon: "", cls: "" }
            return { kind: r.kind, name: r.name || launcher.query, sub: r.kind.toUpperCase(), desc: "Press Enter to execute.", icon: "", cls: "" }
        }
        const b = browseItems[selectedIdx]
        if (!b) return null
        if (b.bKind === "app" && b.entry)
            return { kind: "app", name: b.name, sub: b.subtitle, desc: b.entry.comment || b.entry.id, icon: b.icon, cls: b.cls, entry: b.entry }
        if (b.bKind === "window")
            return { kind: "window", name: b.name, sub: b.subtitle, desc: "Running window (" + b.cls + ")", icon: b.icon, cls: b.cls, winId: b.winId }
        if (b.bKind === "panel")
            return { kind: "panel", name: b.name, sub: b.subtitle, desc: b.comment || "Shell floating panel", icon: b.icon, cls: "", panelKey: b.panelKey }
        return null
    }

    function activateBrowse(idx) {
        const b = browseItems[idx]
        if (!b) return
        if (b.bKind === "app") launcher.launchApp(b.entry)
        else if (b.bKind === "window") { Ui.launcher = false; Windows.activate(b.winId) }
        else if (b.bKind === "panel") { Ui.launcher = false; Panels.bring(b.panelKey) }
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
                launcher.accept(launcher.current)
                return true
            }
            return false
        }
        const n = browseItems.length
        const cols = atelier ? Math.max(1, bentoGrid.cols) : 1
        if (key === Qt.Key_Tab) {
            const mi = navModes.findIndex(m => m.key === mode)
            mode = navModes[(mi + 1) % navModes.length].key
            return true
        }
        if (key === Qt.Key_Backtab) {
            const mi = navModes.findIndex(m => m.key === mode)
            mode = navModes[(mi - 1 + navModes.length) % navModes.length].key
            return true
        }
        if (n === 0) return false
        if (atelier && key === Qt.Key_Right) { selectedIdx = Math.min(n - 1, selectedIdx + 1); return true }
        if (atelier && key === Qt.Key_Left) { selectedIdx = Math.max(0, selectedIdx - 1); return true }
        if (key === Qt.Key_Down) { selectedIdx = Math.min(n - 1, selectedIdx + cols); return true }
        if (key === Qt.Key_Up) { selectedIdx = Math.max(0, selectedIdx - cols); return true }
        if (key === Qt.Key_Return || key === Qt.Key_Enter) {
            activateBrowse(selectedIdx)
            return true
        }
        return false
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        // Atelier mode top horizontal filter ribbon + prefix shortcuts
        Flickable {
            visible: root.atelier
            Layout.fillWidth: true
            implicitHeight: Theme.px(34)
            contentWidth: atelierRibbon.implicitWidth
            contentHeight: height
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Row {
                id: atelierRibbon
                height: parent.height
                spacing: 6
                Repeater {
                    model: root.navModes
                    Rectangle {
                        id: atChip
                        required property var modelData
                        readonly property bool on: !root.searching && root.mode === modelData.key
                        height: parent.height
                        width: atRow.implicitWidth + 18
                        radius: Theme.tonal ? height / 2 : Math.min(Theme.radius, 8)
                        color: on ? Theme.accent : atMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                        border.width: 1
                        border.color: on ? Theme.accent : Theme.lineDim
                        Row {
                            id: atRow
                            anchors.centerIn: parent
                            spacing: 5
                            Txt { text: atChip.modelData.label; color: atChip.on ? Theme.onAccent : Theme.fg; font.pixelSize: Theme.fontSmall; font.bold: atChip.on }
                            Txt { text: atChip.modelData.count; color: atChip.on ? Theme.onAccent : Theme.fgFaint; font.pixelSize: Theme.fontSmall - 2 }
                        }
                        MouseArea {
                            id: atMouse
                            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (root.searching) root.launcher.write("")
                                root.mode = atChip.modelData.key
                                root.launcher.inputField.forceActiveFocus()
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.gap

            // ---------------------------------------------------- Left Mode & Prefix Rail (Command Center mode)
            Rectangle {
                visible: !root.atelier
                Layout.preferredWidth: Theme.px(178)
                Layout.fillHeight: true
                color: Theme.bgAlt
                radius: Math.min(Theme.radius, 10)
                border.width: 1
                border.color: Theme.lineDim

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: [
                                { p: ">", l: "CMD" },
                                { p: ";", l: "CLIP" },
                                { p: "*", l: "KEY" },
                                { p: "?", l: "NOX" }
                            ]
                            Rectangle {
                                id: qBtn
                                required property var modelData
                                readonly property bool active: root.launcher.query.startsWith(modelData.p)
                                Layout.fillWidth: true
                                Layout.preferredHeight: Theme.px(24)
                                radius: Math.min(Theme.radius, 5)
                                color: active ? Theme.accent : qMouse.containsMouse ? Theme.bgRaised : Theme.surface
                                border.width: 1
                                border.color: active ? Theme.accent : Theme.lineDim
                                Txt {
                                    anchors.centerIn: parent
                                    text: qBtn.modelData.l
                                    color: qBtn.active ? Theme.onAccent : Theme.fgDim
                                    font.pixelSize: Theme.fontSmall - 2
                                    font.bold: true
                                }
                                MouseArea {
                                    id: qMouse
                                    anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        root.launcher.write(qBtn.active ? "" : qBtn.modelData.p)
                                        root.launcher.inputField.cursorPosition = root.launcher.inputField.text.length
                                        root.launcher.inputField.forceActiveFocus()
                                    }
                                }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.lineDim }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 2
                        boundsBehavior: Flickable.StopAtBounds
                        model: root.navModes
                        delegate: Rectangle {
                            id: railRow
                            required property var modelData
                            readonly property bool chosen: !root.searching && root.mode === modelData.key
                            width: ListView.view.width
                            height: Theme.px(28)
                            radius: Math.min(Theme.radius, 6)
                            color: chosen ? Theme.accent : railMouse.containsMouse ? Theme.bgRaised : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8; anchors.rightMargin: 8
                                spacing: 6
                                Txt {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    text: railRow.modelData.label
                                    color: railRow.chosen ? Theme.onAccent : Theme.fg
                                    font.pixelSize: Theme.fontSmall
                                    font.bold: railRow.chosen
                                }
                                Txt {
                                    text: railRow.modelData.count
                                    color: railRow.chosen ? Theme.onAccent : Theme.fgFaint
                                    font.pixelSize: Theme.fontSmall - 2
                                }
                            }
                            MouseArea {
                                id: railMouse
                                anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (root.searching) root.launcher.write("")
                                    root.mode = railRow.modelData.key
                                    root.launcher.inputField.forceActiveFocus()
                                }
                            }
                        }
                    }
                }
            }

            // ---------------------------------------------------- Centre Workbench List / Atelier Bento Grid / Search Results
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                // 1. Command Center Browse List
                ListView {
                    id: ccBrowseList
                    anchors.fill: parent
                    visible: !root.searching && !root.atelier
                    clip: true
                    spacing: 3
                    model: root.browseItems
                    currentIndex: root.selectedIdx
                    highlightMoveDuration: 0
                    onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

                    delegate: Rectangle {
                        id: bRow
                        required property var modelData
                        required property int index
                        readonly property bool sel: index === root.selectedIdx
                        readonly property int winCount: modelData.bKind === "app" ? root.appWindows(modelData.entry).length : 0
                        width: ListView.view.width
                        height: Theme.px(40)
                        radius: Math.min(Theme.radius, 7)
                        color: sel ? Theme.accent : bMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                        border.width: sel ? 0 : 1
                        border.color: Theme.lineDim

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10; anchors.rightMargin: 10
                            spacing: 10

                            AppIcon {
                                Layout.preferredWidth: Theme.px(26)
                                Layout.preferredHeight: Theme.px(26)
                                source: root.launcher.iconPathFor(bRow.modelData.icon, bRow.modelData.cls)
                                fallbackText: bRow.modelData.name
                                ink: bRow.sel ? Theme.onAccent : Theme.fg
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Txt {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    text: bRow.modelData.name
                                    color: bRow.sel ? Theme.onAccent : Theme.fg
                                    font.bold: bRow.sel
                                }
                                Txt {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    visible: text !== ""
                                    text: bRow.modelData.subtitle || ""
                                    color: bRow.sel ? Qt.alpha(Theme.onAccent, 0.8) : Theme.fgDim
                                    font.pixelSize: Theme.fontSmall - 1
                                }
                            }
                            Rectangle {
                                visible: bRow.winCount > 0
                                Layout.preferredWidth: Theme.px(20)
                                Layout.preferredHeight: Theme.px(18)
                                radius: height / 2
                                color: bRow.sel ? Theme.onAccent : Theme.bgRaised
                                Txt {
                                    anchors.centerIn: parent
                                    text: bRow.winCount
                                    color: bRow.sel ? Theme.accent : Theme.accent
                                    font.pixelSize: Theme.fontSmall - 2
                                    font.bold: true
                                }
                            }
                        }
                        MouseArea {
                            id: bMouse
                            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            onEntered: root.selectedIdx = bRow.index
                            onClicked: { root.selectedIdx = bRow.index; root.activateBrowse(bRow.index) }
                        }
                    }
                }

                // 2. Atelier Bento Visual Grid
                GridView {
                    id: bentoGrid
                    anchors.fill: parent
                    visible: !root.searching && root.atelier
                    clip: true
                    model: root.browseItems
                    readonly property int minW: Theme.px(138)
                    readonly property int cols: Math.max(2, Math.floor(width / minW))
                    cellWidth: Math.floor(width / cols)
                    cellHeight: Theme.px(116)
                    currentIndex: root.selectedIdx
                    highlightMoveDuration: 0
                    onCurrentIndexChanged: positionViewAtIndex(currentIndex, GridView.Contain)

                    delegate: Item {
                        id: bentoCell
                        required property var modelData
                        required property int index
                        readonly property bool sel: index === root.selectedIdx
                        width: bentoGrid.cellWidth
                        height: bentoGrid.cellHeight

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 4
                            radius: Math.min(Theme.radius, 12)
                            color: bentoCell.sel ? Theme.accent : bentoMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                            border.width: 1
                            border.color: bentoCell.sel ? Theme.accent : Theme.lineDim

                            Column {
                                anchors.centerIn: parent
                                width: parent.width - 14
                                spacing: 5
                                AppIcon {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: Theme.px(48); height: Theme.px(48)
                                    source: root.launcher.iconPathFor(bentoCell.modelData.icon, bentoCell.modelData.cls)
                                    fallbackText: bentoCell.modelData.name
                                    ink: bentoCell.sel ? Theme.onAccent : Theme.fg
                                }
                                Txt {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideRight
                                    text: bentoCell.modelData.name
                                    color: bentoCell.sel ? Theme.onAccent : Theme.fg
                                    font.pixelSize: Theme.fontSmall
                                    font.bold: bentoCell.sel
                                }
                            }
                            MouseArea {
                                id: bentoMouse
                                anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                onEntered: root.selectedIdx = bentoCell.index
                                onClicked: { root.selectedIdx = bentoCell.index; root.activateBrowse(bentoCell.index) }
                            }
                        }
                    }
                }

                // 3. Ranked Search Results List (shared by Command Center & Atelier when query !== "")
                ListView {
                    anchors.fill: parent
                    visible: root.searching
                    clip: true
                    spacing: 3
                    model: root.launcher.results
                    currentIndex: root.launcher.current
                    highlightMoveDuration: 0
                    onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

                    delegate: Rectangle {
                        id: srRow
                        required property var modelData
                        required property int index
                        readonly property bool sel: index === root.launcher.current
                        width: ListView.view.width
                        height: Theme.px(40)
                        radius: Math.min(Theme.radius, 7)
                        color: sel ? Theme.accent : srMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                        border.width: sel ? 0 : 1
                        border.color: Theme.lineDim

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10; anchors.rightMargin: 10
                            spacing: 10

                            ClipThumbnail {
                                id: clipImage
                                entry: srRow.modelData
                                Layout.preferredWidth: Theme.px(34)
                                Layout.preferredHeight: Theme.px(34)
                            }
                            AppIcon {
                                visible: srRow.modelData.kind === "app"
                                Layout.preferredWidth: Theme.px(26)
                                Layout.preferredHeight: Theme.px(26)
                                source: srRow.modelData.kind === "app" ? root.launcher.iconPathFor(srRow.modelData.entry.icon, srRow.modelData.entry.id) : ""
                                fallbackText: srRow.modelData.kind === "app" ? srRow.modelData.name : ""
                                ink: srRow.sel ? Theme.onAccent : Theme.fg
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Txt {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    text: srRow.modelData.kind === "palette" ? ">" + srRow.modelData.name
                                        : srRow.modelData.kind === "cmd" ? "$ " + srRow.modelData.cmd
                                        : srRow.modelData.name
                                    color: srRow.sel ? Theme.onAccent : Theme.fg
                                    font.bold: srRow.sel
                                }
                                Txt {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    visible: text !== ""
                                    text: srRow.modelData.kind === "app" ? (srRow.modelData.entry.genericName || "")
                                        : srRow.modelData.kind === "palette" ? srRow.modelData.entry.desc
                                        : srRow.modelData.kind === "path" ? srRow.modelData.path : srRow.modelData.place || ""
                                    color: srRow.sel ? Qt.alpha(Theme.onAccent, 0.8) : Theme.fgDim
                                    font.pixelSize: Theme.fontSmall - 1
                                }
                            }
                        }
                        MouseArea {
                            id: srMouse
                            anchors.fill: parent; hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            cursorShape: Qt.PointingHandCursor
                            onEntered: byPointer()
                            onPositionChanged: ev => { byPointer(); root.launcher.carry.moved(srMouse, ev) }
                            preventStealing: srRow.modelData.kind === "file"
                            onPressed: ev => root.launcher.carry.pressed(srRow.modelData, ev)
                            function byPointer() { if (Keep.moved(root.pointer, mapToItem(null, mouseX, mouseY))) root.launcher.current = srRow.index }
                            onClicked: ev => {
                                root.launcher.current = srRow.index
                                if (ev.button === Qt.RightButton)
                                    root.launcher.thingMenu(srRow.modelData, srMouse.mapToItem(null, ev.x, ev.y))
                                else
                                    root.launcher.accept(srRow.index)
                            }
                        }
                    }
                }
            }

            // ---------------------------------------------------- Right Live Inspector & Action Pane
            Rectangle {
                Layout.preferredWidth: Theme.px(256)
                Layout.fillHeight: true
                color: Theme.bgAlt
                radius: Math.min(Theme.radius, 10)
                border.width: 1
                border.color: Theme.lineDim

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        visible: root.currentInspector !== null
                        spacing: 10
                        AppIcon {
                            visible: !!(root.currentInspector && (root.currentInspector.icon !== "" || root.currentInspector.kind === "app"))
                            Layout.preferredWidth: Theme.px(48)
                            Layout.preferredHeight: Theme.px(48)
                            source: root.currentInspector ? root.launcher.iconPathFor(root.currentInspector.icon, root.currentInspector.cls) : ""
                            fallbackText: root.currentInspector ? root.currentInspector.name : ""
                            ink: Theme.fg
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Txt {
                                Layout.fillWidth: true
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                text: root.currentInspector ? root.currentInspector.name : ""
                                font.pixelSize: Theme.fontLarge
                                font.bold: true
                            }
                            Txt {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: root.currentInspector ? String(root.currentInspector.sub || "") : ""
                                color: Theme.accent
                                font.pixelSize: Theme.fontSmall
                            }
                        }
                    }

                    Txt {
                        visible: root.currentInspector !== null
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        maximumLineCount: 5
                        elide: Text.ElideRight
                        text: root.currentInspector ? String(root.currentInspector.desc || "") : ""
                        color: Theme.fgDim
                        font.family: root.currentInspector && root.currentInspector.kind === "calc" ? Theme.terminalFont : Theme.font
                        font.pixelSize: Theme.fontSmall
                    }

                    Rectangle { visible: root.currentInspector !== null; Layout.fillWidth: true; height: 1; color: Theme.lineDim }

                    // Running windows of the inspected application
                    ColumnLayout {
                        readonly property var wins: root.currentInspector && root.currentInspector.entry ? root.appWindows(root.currentInspector.entry) : []
                        visible: wins.length > 0
                        Layout.fillWidth: true
                        spacing: 4
                        Txt { text: "OPEN WINDOWS (" + parent.wins.length + ")"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall - 2; font.bold: true }
                        Repeater {
                            model: parent.wins.slice(0, 3)
                            RowLayout {
                                id: wItem
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 4
                                Btn {
                                    Layout.fillWidth: true
                                    label: String((wItem.modelData.id && wItem.modelData.id.title) || wItem.modelData.cls).slice(0, 24)
                                    fontSize: Theme.fontSmall - 1
                                    onClicked: { Ui.launcher = false; Windows.activate(wItem.modelData.id) }
                                }
                                Btn {
                                    label: "\u00D7"
                                    danger: true
                                    fontSize: Theme.fontSmall - 1
                                    onClicked: Windows.closeWindow(wItem.modelData.id)
                                }
                            }
                        }
                    }

                    // File actions when inspecting a filesystem path
                    ColumnLayout {
                        visible: !!(root.currentInspector && (root.currentInspector.kind === "path" || root.currentInspector.kind === "file"))
                        Layout.fillWidth: true
                        spacing: 4
                        Btn {
                            Layout.fillWidth: true
                            label: "Quick Look (Ctrl+Space)"
                            onClicked: if (root.currentInspector && root.currentInspector.path) QuickLook.open(root.currentInspector.path)
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Btn {
                                Layout.fillWidth: true
                                label: "Reveal"
                                onClicked: if (root.currentInspector && root.currentInspector.path) { Ui.launcher = false; Icons.openFolder(root.currentInspector.path, true) }
                            }
                            Btn {
                                visible: Nox.offered("files")
                                Layout.fillWidth: true
                                label: "To NOX"
                                onClicked: if (root.currentInspector && root.currentInspector.path) { Ui.launcher = false; Nox.attachPath(root.currentInspector.path, false) }
                            }
                        }
                    }

                    Item { Layout.fillHeight: true }

                    // App pin & open actions
                    RowLayout {
                        visible: root.currentInspector !== null
                        Layout.fillWidth: true
                        spacing: 6
                        Btn {
                            visible: !!(root.currentInspector && root.currentInspector.entry)
                            Layout.fillWidth: true
                            label: root.currentInspector && root.currentInspector.entry && root.isPinned(root.currentInspector.entry) ? "Unpin" : "Pin"
                            onClicked: if (root.currentInspector && root.currentInspector.entry) Pins.toggle(root.pinKeyFor(root.currentInspector.entry))
                        }
                        Btn {
                            Layout.fillWidth: true
                            active: true
                            label: "Open \u21B5"
                            onClicked: {
                                if (root.searching) root.launcher.accept(root.launcher.current)
                                else root.activateBrowse(root.selectedIdx)
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.lineDim }

                    // Live mini system vitals footer
                    RowLayout {
                        Layout.fillWidth: true
                        Txt { text: "CPU " + Math.round(SysMon.cpu * 100) + "%"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall - 2 }
                        Item { Layout.fillWidth: true }
                        Txt { text: "MEM " + Math.round(SysMon.mem * 100) + "%"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall - 2 }
                        Item { Layout.fillWidth: true; visible: SysMon.batPct >= 0 }
                        Txt { visible: SysMon.batPct >= 0; text: "BAT " + SysMon.batPct + "%"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall - 2 }
                    }
                }
            }
        }
    }
}
