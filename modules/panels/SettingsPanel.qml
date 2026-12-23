// SettingsPanel.qml — TUNER: every knob of the shell (Config), of the look (Theme),
// KDE's own input settings and your global shortcuts. Everything applies live.
// Laid out like KDE's and COSMIC's settings: a searchable sidebar of pages under category headings, and on each page
// its settings in sections, each a row with what it is on the left and its control on the right. A setting that
// differs from the applied preset is marked and can be put back one by one or a page at a time.
// The CIRRUS Control Panel (aero) keeps its own layout: AeroControlPanel, AeroSettingRow, aeroPages.js.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import qs.modules.bar   // ListRow
import qs.modules.settings
import "../settings/aeroPages.js" as AeroPages
import "../settings/settingsPages.js" as Pages

FloatingPanel {
    id: root
    key: "cfg"
    defaultWidth: 940
    defaultHeight: 640
    minWidth: 620
    minHeight: 380
    modern: true

    property string group: aero && Settings.requestedDomain === "PRESETS" ? "AERO HOME" : pageFor(Settings.requestedDomain)
    function pageFor(domain) { return aero ? domain : Pages.page(domain) }
    function on(name) { return !searching && group === pageFor(name) }      // the page that shows this group is open
    readonly property bool aeroHome: aero && group === "AERO HOME"
    property var backPages: []
    property var forwardPages: []
    property string previousPage: ""
    property Item firstNavItem: null                 // the first page in the sidebar: where Tab goes from the search
    Component.onCompleted: { previousPage = group; Settings.shownPage = group; unfold(group) }
    property bool restoringPage: false
    function travel(backward) {
        const source = backward ? backPages : forwardPages
        if (!source.length) return
        const target = source[source.length - 1]
        if (backward) { backPages = source.slice(0, -1); forwardPages = forwardPages.concat([group]) }
        else { forwardPages = source.slice(0, -1); backPages = backPages.concat([group]) }
        restoringPage = true
        group = target
        restoringPage = false
    }
    // CIRRUS has pages the others do not, and the other way round: a preset changed under the open window keeps the place
    onAeroChanged: if (!aero) group = group === "AERO HOME" ? "PRESETS" : Pages.page(group)
    headerToolsVisible: !aeroHome
    Connections {
        target: Settings
        function onDomainRequested(domain) {
            root.searchQuery = ""
            root.group = root.pageFor(domain)
        }
    }
    onGroupChanged: {
        Settings.shownPage = group
        if (aero && !restoringPage && previousPage !== "" && previousPage !== group) {
            backPages = backPages.concat([previousPage]).slice(-50)
            forwardPages = []
        }
        previousPage = group
        searchQuery = ""
        unfold(group)
        settingsScroll.contentY = 0
    }
    Shortcut { sequence: "Alt+Left"; enabled: root.aero; onActivated: root.travel(true) }
    Shortcut { sequence: "Alt+Right"; enabled: root.aero; onActivated: root.travel(false) }
    // The sidebar lists only the pages that have something in this session (KDE lists only the modules that apply).
    // more colour schemes: the community catalogue's page of them (checked 2026-12-10) and the folder one is saved into
    property bool browsingColours: false
    readonly property string moreColours: "https://store.kde.org/browse?cat=112&ord=rating"
    function openSchemes() {
        Quickshell.execDetached(["sh", "-c", "mkdir -p \"$1\" && exec sh \"$2\" \"$1\"", "sh", (Quickshell.env("XDG_DATA_HOME") || Quickshell.env("HOME") + "/.local/share") + "/color-schemes", Quickshell.shellPath("scripts/open-folder.sh")])
    }
    // the settings of a page: a group in the Control Panel, else what settingsPages.js puts there
    function itemsOn(g) { return aero ? Settings.itemsOf(g) : Settings.schema.filter(i => Pages.pageOf(i) === g) }
    function pageShown(g) { return Pages.special.indexOf(g) >= 0 || itemsOn(g).some(i => !i.editorOnly && Settings.shown(i)) }
    // the category that is unfolded in the sidebar: the open page's, or the one you unfold
    property string unfolded: "Appearance"
    function unfold(page) { const c = Pages.categories.find(c => c.title !== "" && c.groups.indexOf(page) >= 0); if (c) unfolded = c.title }
    readonly property var navCategories: Pages.categories
        .map(c => ({ title: c.title, groups: c.groups.filter(g => root.pageShown(g)) }))
        .filter(c => c.groups.length > 0)
    readonly property var leafGroups: navCategories.reduce((all, c) => all.concat(c.groups), [])
    // how many settings of each page differ from the applied preset: the sidebar's dots and each page's reset
    readonly property var changedGroups: {
        const m = {}
        for (const i of Settings.schema) if (!i.editorOnly && Settings.shown(i) && Settings.differs(i)) { const p = root.aero ? i.group : Pages.pageOf(i); m[p] = (m[p] || 0) + 1 }
        return m
    }
    readonly property int changedTotal: Object.keys(changedGroups).reduce((n, g) => n + changedGroups[g], 0)
    readonly property int pageChanges: changedGroups[group] || 0
    property var openExtras: ({})                 // pages whose "From other presets" section is unfolded

    function openSection(index) {
        const c = navCategories[index]
        if (c) { searchQuery = ""; group = c.groups[0] }
    }
    function cycleGroup(delta) {
        let i = leafGroups.indexOf(group)
        if (i < 0) i = 0
        group = leafGroups[(i + delta + leafGroups.length) % leafGroups.length]
    }
    panelTitle: "Settings"
    subtitle: aero ? "" : Config.presetName !== "" ? Config.presetName + (changedTotal > 0 ? "  ·  " + changedTotal + " changed" : "")
        : "Make this desktop yours"

    // ---------------------------------------------------------------- key capture
    property int capturing: -1       // index in Shortcuts.binds, -2 = the new binding
    property string pendingKey: ""
    property string pendingAction: "ui:launcher"
    property int picking: -3         // which row's action list is open (-2 = the new one)
    property string captureHint: ""
    property bool themeListOpen: false
    property bool presetListOpen: false
    property bool presetVariants: false           // the list shows the heads; their variants on request (PRESETS D28)
    property int presetIndex: 0
    readonly property var chosenPreset: aero ? Settings.presets[presetIndex] || null : null
    property string customPresetName: ""
    property string searchQuery: ""
    readonly property bool searching: searchQuery.trim() !== ""
    readonly property var matchingSettings: {
        const tokens = searchQuery.toLowerCase().trim().split(/\s+/)
        return Settings.schema.filter(i => !i.editorOnly && Settings.shown(i) && tokens.every(t => Pages.searchText(i).indexOf(t) >= 0))
    }
    readonly property var pageMatches: {
        if (!searching) return []
        const aliases = { NETWORK: "wifi ethernet internet vpn connection", SOUND: "audio volume microphone speakers devices mixer", BLUETOOTH: "pair devices wireless", DISPLAYS: "monitor resolution scale refresh brightness night", POWER: "battery energy suspend sleep idle", LOCK: "security password inactivity lock" }
        const tokens = searchQuery.toLowerCase().trim().split(/\s+/)
        return leafGroups.filter(g => tokens.every(t => (g + " " + Pages.title(g) + " " + Pages.about(g) + " " + (aliases[g] || "") + " " + Pages.words(g)).toLowerCase().indexOf(t) >= 0))
    }
    // what the page shows as rows, in sections; search results are sections too, one per page
    readonly property var pageSections: {
        if (aero) return []
        if (searching) {
            const by = {}
            for (const i of matchingSettings) { const p = Pages.pageOf(i); (by[p] = by[p] || []).push(i) }
            const order = leafGroups.concat(Object.keys(by).filter(g => leafGroups.indexOf(g) < 0))
            return order.filter(g => by[g]).map(g => ({ title: Pages.title(g), items: by[g], extra: false }))
        }
        if (["PRESETS", "SHORTCUTS", "PARTS", "MY CHANGES"].indexOf(group) >= 0) return []
        return Pages.sectionsOf(group, itemsOn(group).filter(i => !i.editorOnly && Settings.shown(i)), Config.presetName)
    }
    // what a page needs said before its settings
    readonly property string pageNote: group === "LOCK" ? (Compositor.nativeSession ? "Session locking uses hyprlock. Inactivity and locking before sleep are managed by the desktop idle service."
            : "the ZORIA lock screen is Plasma's own locker (real PAM) with our screen on top — "
            + "install it once with  sh ~/.config/zoria-extras/install-lockscreen.sh  ·  "
            + "notification text never leaves the shell, only the count does")
        : group === "INPUT" ? (Compositor.labwc ? "Input settings are saved in your desktop configuration and applied through labwc."
            : Compositor.nativeSession ? "these are this session's own settings (~/.config/zoria/input.json). What you set here is written "
            + "into the generated Hyprland / Wayfire part and applied straight away; what you leave alone stays as your compositor has it."
            : "these are KDE's own settings (kcminputrc, kxkbrc) written as your user and applied straight away — "
            + "nothing here needs a password, and nothing system-wide is touched. That is the admin panel's job.")
        : group === "LOOK" ? (Compositor.hyprland ? "What is behind the glass presets' surfaces is blurred by Hyprland."
            : "Transparent surfaces show what is behind them as it is: this session has no blur for them.")
        : ""
    Shortcut { sequence: "Ctrl+F"; onActivated: (root.aero ? searchInput : navSearch).forceActiveFocus() }
    // as in KDE's settings, typing goes straight into the search when the window opens
    Connections {
        target: root
        function onVisibleChanged() { if (root.visible && !root.aero) navSearch.forceActiveFocus() }
    }

    Shortcut { sequence: "Ctrl+1"; onActivated: root.openSection(0) }
    Shortcut { sequence: "Ctrl+2"; onActivated: root.openSection(1) }
    Shortcut { sequence: "Ctrl+3"; onActivated: root.openSection(2) }
    Shortcut { sequence: "Ctrl+4"; onActivated: root.openSection(3) }
    Shortcut { sequence: "Ctrl+5"; onActivated: root.openSection(4) }
    Shortcut { sequence: "Ctrl+6"; onActivated: root.openSection(5) }
    Shortcut { sequence: "Ctrl+Tab"; onActivated: root.cycleGroup(1) }
    Shortcut { sequence: "Ctrl+Shift+Tab"; onActivated: root.cycleGroup(-1) }

    function keyName(ev) {
        const k = ev.key
        // A modifier on its own is not a shortcut KWin can register. Bare Meta is a
        // different mechanism entirely (KWin's "modifier only" shortcut) and lives in
        // Settings → Keyboard and mouse, so say that instead of silently ignoring the key.
        if (k === Qt.Key_Meta || k === Qt.Key_Super_L || k === Qt.Key_Super_R) {
            captureHint = "Meta on its own is not a shortcut — set it in Keyboard and mouse → “Meta alone opens”"
            return ""
        }
        if (k === Qt.Key_Control || k === Qt.Key_Alt || k === Qt.Key_Shift
            || k === Qt.Key_AltGr || k === Qt.Key_CapsLock) {
            captureHint = "hold the modifier and press a key — a modifier alone cannot be bound"
            return ""
        }
        let name = ""
        if (k >= Qt.Key_F1 && k <= Qt.Key_F35) name = "F" + (k - Qt.Key_F1 + 1)
        else if (k >= Qt.Key_A && k <= Qt.Key_Z) name = String.fromCharCode(k)
        else if (k >= Qt.Key_0 && k <= Qt.Key_9) name = String.fromCharCode(k)
        else if (k === Qt.Key_Space) name = "Space"
        else if (k === Qt.Key_Return || k === Qt.Key_Enter) name = "Return"
        else if (k === Qt.Key_Tab) name = "Tab"
        else if (k === Qt.Key_Backspace) name = "Backspace"
        else if (k === Qt.Key_Delete) name = "Delete"
        else if (k === Qt.Key_Home) name = "Home"
        else if (k === Qt.Key_End) name = "End"
        else if (k === Qt.Key_PageUp) name = "PgUp"
        else if (k === Qt.Key_PageDown) name = "PgDown"
        else if (k === Qt.Key_Left) name = "Left"
        else if (k === Qt.Key_Right) name = "Right"
        else if (k === Qt.Key_Up) name = "Up"
        else if (k === Qt.Key_Down) name = "Down"
        else if (k === Qt.Key_Print) name = "Print"
        else if (k === Qt.Key_Escape) name = "Esc"
        else if (ev.text && ev.text.trim() !== "") name = ev.text.toUpperCase()
        if (name === "") return ""
        let mods = ""
        if (ev.modifiers & Qt.MetaModifier) mods += "Meta+"
        if (ev.modifiers & Qt.ControlModifier) mods += "Ctrl+"
        if (ev.modifiers & Qt.AltModifier) mods += "Alt+"
        if (ev.modifiers & Qt.ShiftModifier) mods += "Shift+"
        return mods + name
    }
    function captured(combo) {
        if (combo === "") return
        captureHint = ""
        if (capturing === -2) pendingKey = combo
        else if (capturing >= 0) Shortcuts.setKey(capturing, combo)
        capturing = -1
    }

    // Outside the Control Panel, starting over lives on the My changes page, away from the close button.
    headerExtra: [
        Btn {
            visible: root.aero && !root.aeroHome
            label: "Restore defaults"
            flat: true
            fontSize: 10
            enabled: Settings.changedCount > 0
            confirm: true
            onClicked: Settings.resetAll()
        }
    ]

    RowLayout {
        anchors.fill: parent
        spacing: Theme.gap

        // ----------------------------------------------------------- groups
        Box {
            Layout.preferredWidth: root.aero ? 180 : 230
            Layout.fillHeight: true
            color: Theme.bgAlt
            radius: Theme.radius
            brackets: false
            shadowEnabled: !root.aero
            border.color: Theme.lineDim

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 1
                spacing: 0

                // search over every page and setting (the Control Panel has its own box above the page)
                Rectangle {
                    visible: !root.aero
                    Layout.fillWidth: true
                    Layout.margins: 8
                    Layout.bottomMargin: 2
                    implicitHeight: 32
                    radius: Math.min(Theme.radius, 6)
                    color: Theme.bg
                    border.width: 1
                    border.color: navSearch.activeFocus ? Theme.accent : Theme.lineDim
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 9
                        anchors.rightMargin: 9
                        spacing: 7
                        Txt { text: Theme.gSearch; color: Theme.fgDim; font.pixelSize: Theme.fontNormal }
                        TextInput {
                            id: navSearch
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            verticalAlignment: TextInput.AlignVCenter
                            clip: true
                            color: Theme.fg
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSmall
                            selectByMouse: true
                            selectionColor: Theme.accent
                            selectedTextColor: Theme.onAccent
                            text: root.searchQuery
                            onTextEdited: root.searchQuery = text
                            Keys.onEscapePressed: ev => { if (root.searching) root.searchQuery = ""; else ev.accepted = false }   // empty: Esc closes
                            // Tab goes on to the pages (the window's header comes later in the chain)
                            Keys.onTabPressed: ev => { if (root.firstNavItem) { root.firstNavItem.forceActiveFocus(Qt.TabFocusReason); ev.accepted = true } }
                            Txt {
                                visible: parent.text === ""
                                text: "Search"
                                color: Theme.fgFaint
                                font.pixelSize: Theme.fontSmall
                                height: parent.height
                            }
                        }
                        Txt {
                            visible: root.searching
                            text: Theme.gClose
                            color: closeSearch.containsMouse ? Theme.fg : Theme.fgFaint
                            font.pixelSize: Theme.fontNormal
                            MouseArea { id: closeSearch; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.searchQuery = "" }
                        }
                        Txt { visible: !root.searching; text: "Ctrl+F"; color: Theme.fgFaint; font.pixelSize: 9 }
                    }
                }

                Flickable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentHeight: navigation.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    Column {
                        id: navigation
                        width: parent.width

                        Repeater {
                            model: root.aero ? AeroPages.related(root.group) : []
                            ListRow {
                                required property var modelData
                                width: parent.width
                                text: modelData.header
                                    ? ((modelData.group === "" ? (modelData.open ? "▾ " : "▸ ") : "") + modelData.label)
                                    : "    " + modelData.label.toLowerCase()
                                current: modelData.group !== "" && root.group === modelData.group
                                onClicked: if (modelData.group !== "") root.group = modelData.group
                            }
                        }

                        // pages under their category headings, each with its icon; a dot marks a page with changes
                        Repeater {
                            model: root.aero ? [] : root.navCategories
                            Column {
                                id: category
                                required property var modelData
                                width: navigation.width
                                readonly property bool open: modelData.title === "" || root.unfolded === modelData.title
                                SettingsCategory {
                                    visible: category.modelData.title !== ""
                                    x: 6
                                    width: navigation.width - 12
                                    title: category.modelData.title
                                    open: category.open
                                    pages: category.modelData.groups.length
                                    changed: category.modelData.groups.some(g => (root.changedGroups[g] || 0) > 0)
                                    onToggled: root.unfolded = open ? "" : title
                                }
                                Repeater {
                                    model: category.modelData.groups
                                    Rectangle {
                                        id: navItem
                                        required property string modelData
                                        visible: category.open
                                        readonly property bool current: !root.searching && root.group === modelData
                                        x: 6
                                        width: navigation.width - 12
                                        height: 30
                                        radius: Math.min(Theme.radius, 6)
                                        color: current ? Theme.accent : navMouse.containsMouse || activeFocus ? Theme.bgRaised : "transparent"
                                        border.width: activeFocus ? 1 : 0
                                        border.color: Theme.accent
                                        // keyboard-only use: Tab reaches each page, Enter or Space opens it, Up and Down move between them
                                        activeFocusOnTab: true
                                        Keys.onPressed: ev => {
                                            if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) {
                                                root.searchQuery = ""; root.group = navItem.modelData; ev.accepted = true
                                            } else if (ev.key === Qt.Key_Down || ev.key === Qt.Key_Up) {
                                                const next = navItem.nextItemInFocusChain(ev.key === Qt.Key_Down)
                                                if (next) next.forceActiveFocus(ev.key === Qt.Key_Down ? Qt.TabFocusReason : Qt.BacktabFocusReason)
                                                ev.accepted = true
                                            }
                                        }
                                        Keys.onBacktabPressed: ev => {
                                            if (root.firstNavItem === navItem) { navSearch.forceActiveFocus(Qt.BacktabFocusReason); ev.accepted = true }
                                            else ev.accepted = false
                                        }
                                        Component.onCompleted: if (modelData === root.navCategories[0].groups[0]) root.firstNavItem = navItem
                                        Accessible.role: Accessible.PageTab
                                        Accessible.name: Pages.title(modelData)
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 8
                                            anchors.rightMargin: 9
                                            spacing: 9
                                            Txt {
                                                Layout.preferredWidth: 18
                                                horizontalAlignment: Text.AlignHCenter
                                                text: navItem.modelData === "BAR" && Config.barPosition === "top" ? Theme.g(0xF06FC) : Pages.icon(navItem.modelData)
                                                color: navItem.current ? Theme.onAccent : Theme.fgDim
                                                font.pixelSize: Theme.fontNormal + 2
                                            }
                                            Txt {
                                                Layout.fillWidth: true
                                                text: Pages.title(navItem.modelData)
                                                color: navItem.current ? Theme.onAccent : Theme.fg
                                                font.pixelSize: Theme.fontNormal
                                                elide: Text.ElideRight
                                            }
                                            Rectangle {
                                                visible: (root.changedGroups[navItem.modelData] || 0) > 0
                                                implicitWidth: 6
                                                implicitHeight: 6
                                                radius: Theme.radius > 0 ? 3 : 0
                                                color: navItem.current ? Theme.onAccent : Theme.accent
                                            }
                                        }
                                        MouseArea {
                                            id: navMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: { root.searchQuery = ""; root.group = navItem.modelData }
                                        }
                                    }
                                }
                            }
                        }
                        Item { width: 1; height: 8 }
                    }
                }
            }
        }

        // ----------------------------------------------------------- rows of the group
        Flickable {
            id: settingsScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentHeight: rows.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: rows
                width: parent.width - (root.aero ? 0 : 12)
                spacing: root.aero ? 6 : 10

                RowLayout {
                    visible: root.aero
                    width: rows.width
                    Btn { label: "←"; enabled: root.backPages.length > 0; onClicked: root.travel(true) }
                    Btn { label: "→"; enabled: root.forwardPages.length > 0; onClicked: root.travel(false) }
                    AeroLink { text: "Settings"; onClicked: root.group = "AERO HOME" }
                    Text { visible: !root.aeroHome; textFormat: Text.PlainText; text: "›  " + AeroPages.title(root.group); color: Theme.aeroInk; elide: Text.ElideRight; Layout.fillWidth: true }
                }

                Rectangle {
                    width: rows.width
                    height: 38
                    radius: root.aero ? 2 : 8
                    color: Theme.bgAlt
                    border.width: searchInput.activeFocus ? 1 : 0
                    border.color: Theme.accent
                    visible: root.aero

                    Row {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 10
                        spacing: 8
                        Txt {
                            text: Theme.gSearch
                            color: Theme.fgDim
                            height: parent.height
                            verticalAlignment: Text.AlignVCenter
                        }
                        TextInput {
                            id: searchInput
                            width: parent.width - 34
                            height: parent.height
                            verticalAlignment: TextInput.AlignVCenter
                            color: Theme.fg
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSmall
                            selectByMouse: true
                            text: root.searchQuery
                            onTextEdited: root.searchQuery = text
                            Txt {
                                visible: parent.text === ""
                                text: "Search all settings…"
                                color: Theme.fgFaint
                                height: parent.height
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }

                // the page: its title, what it is for, and putting its settings back to the preset
                RowLayout {
                    visible: !root.aero
                    width: rows.width
                    spacing: 12
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Txt {
                            Layout.fillWidth: true
                            text: root.searching ? "Search results" : Pages.title(root.group)
                            font.pixelSize: Theme.fontLarge + 4
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Txt {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: root.searching ? root.matchingSettings.length + (root.matchingSettings.length === 1 ? " setting and " : " settings and ")
                                + root.pageMatches.length + (root.pageMatches.length === 1 ? " page match" : " pages match")
                                : Pages.about(root.group)
                            color: Theme.fgDim
                            font.pixelSize: Theme.fontSmall
                            wrapMode: Text.Wrap
                        }
                    }
                    // the bar, the dock and panels of your own are easier placed on the desktop itself (ROADMAP 7.1, 7.2)
                    Btn {
                        visible: !root.searching && ["BAR", "DOCK", "WORKSPACES", "PANELS"].indexOf(root.group) >= 0
                        label: "Arrange on desktop"
                        onClicked: Settings.arrangeDesktop()
                    }
                    Btn {
                        visible: !root.searching && root.pageChanges > 0
                        label: "Reset page"
                        confirm: true
                        confirmLabel: "Reset " + root.pageChanges + (root.pageChanges === 1 ? " setting?" : " settings?")
                        onClicked: root.aero ? Settings.restoreGroup(root.group) : Settings.restoreGroup(root.group, root.itemsOn(root.group).map(i => i.key))
                    }
                }

                RowLayout {
                    width: rows.width
                    visible: root.aero && (root.searching || !root.aeroHome)
                    Txt {
                        text: root.searching ? "Search results" : root.aero ? AeroPages.title(root.group) : root.group
                        font.family: Theme.font
                        font.pixelSize: root.aero ? 20 : Theme.fontLarge
                        color: root.aero ? Theme.aeroHead : Theme.fg
                        font.bold: !root.aero
                    }
                    Txt {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                        text: (root.searching ? root.matchingSettings.length : Settings.itemsOf(root.group).length) + " settings"
                        color: Theme.fgFaint
                        font.pixelSize: 10
                    }
                }

                Txt {
                    width: rows.width
                    text: SystemSettings.status
                    visible: text !== ""
                    wrapMode: Text.WordWrap
                    color: Theme.fgDim
                }

                Txt {
                    width: rows.width
                    text: SystemSettings.unavailable.join("\n")
                    visible: text !== ""
                    wrapMode: Text.WordWrap
                    color: Theme.amber
                }

                // what a page needs said first
                Rectangle {
                    visible: !root.aero && !root.searching && root.pageNote !== ""
                    width: rows.width
                    implicitHeight: noteText.implicitHeight + 20
                    radius: Theme.radius
                    color: Theme.alpha(Theme.accent, 0.10)
                    border.width: 1
                    border.color: Theme.alpha(Theme.accent, 0.35)
                    Txt {
                        id: noteIcon
                        x: 12
                        y: 10
                        text: Theme.g(0xF02FD)
                        color: Theme.accent
                        font.pixelSize: Theme.fontNormal + 2
                    }
                    Txt {
                        id: noteText
                        x: noteIcon.visible ? 38 : 12
                        y: 10
                        width: parent.width - x - 12
                        text: Pages.sentence(root.pageNote)
                        color: Theme.fg
                        font.pixelSize: Theme.fontSmall
                        wrapMode: Text.Wrap
                    }
                }

                Repeater {
                    model: root.aero ? root.pageMatches : []
                    ListRow {
                        required property string modelData
                        width: rows.width
                        text: AeroPages.title(modelData)
                        detail: "Open settings page"
                        onClicked: Settings.openDomain(modelData)
                    }
                }
                // pages whose name matches, above the settings that match
                Repeater {
                    model: root.aero ? [] : root.pageMatches
                    Rectangle {
                        id: pageLink
                        required property string modelData
                        width: rows.width
                        height: 44
                        radius: Theme.radius
                        color: linkMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                        border.width: 1
                        border.color: Theme.lineDim
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            spacing: 12
                            Txt { text: Pages.icon(pageLink.modelData); color: Theme.fgDim; font.pixelSize: Theme.fontNormal + 4 }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1
                                Txt { text: Pages.title(pageLink.modelData); font.pixelSize: Theme.fontNormal }
                                Txt { Layout.fillWidth: true; text: Pages.about(pageLink.modelData); color: Theme.fgDim; font.pixelSize: Math.max(9, Theme.fontSmall - 1); elide: Text.ElideRight }
                            }
                            Txt { text: "›"; color: Theme.fgDim; font.pixelSize: Theme.fontLarge }
                        }
                        MouseArea { id: linkMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Settings.openDomain(pageLink.modelData) }
                    }
                }

                LaterPage {
                    width: rows.width
                    here: root.aeroHome && !root.searching
                    sourceComponent: AeroControlPanel {
                        onOpenPage: key => Settings.openDomain(key)
                    }
                }

                // ----------------------------------------------------------- whole looks
                LaterPage {
                    width: rows.width
                    here: root.aero && root.on("PRESETS")
                    sourceComponent: Rectangle {
                        id: presetPicker
                        implicitHeight: 48
                        color: Theme.bgAlt
                        border.width: 1
                        border.color: Theme.lineDim
                        radius: 8
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 6
                            spacing: 8
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Txt {
                                    Layout.fillWidth: true
                                    text: root.chosenPreset ? root.chosenPreset.name : "PRESET"
                                    font.family: Theme.fontDisplay
                                    font.pixelSize: 17
                                    elide: Text.ElideRight
                                }
                                Txt {
                                    Layout.fillWidth: true
                                    text: root.chosenPreset ? root.chosenPreset.about : ""
                                    color: Theme.fgDim
                                    font.pixelSize: 10
                                    elide: Text.ElideRight
                                }
                            }
                            Btn { label: root.presetListOpen ? "CLOSE ▴" : "CHOOSE ▾"; fontSize: 10; onClicked: root.presetListOpen = !root.presetListOpen }
                            Btn {
                                label: "APPLY"
                                fontSize: 10
                                onClicked: if (root.chosenPreset) Settings.applyPreset(root.chosenPreset)
                            }
                            Btn {
                                label: "REVERT"
                                fontSize: 10
                                enabled: Settings.canRevertPreset
                                onClicked: Settings.revertPreset()
                            }
                        }
                    }
                }
                LaterPage {
                    width: rows.width
                    here: root.aero && root.on("PRESETS")
                    sourceComponent: RowLayout {
                        spacing: 6
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 28
                            radius: 5
                            color: Theme.bgAlt
                            border.width: 1
                            border.color: Theme.lineDim
                            TextInput {
                                id: customPresetInput
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                verticalAlignment: TextInput.AlignVCenter
                                text: root.customPresetName
                                onTextChanged: root.customPresetName = text
                                color: Theme.fg
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSmall
                                selectByMouse: true
                                Txt { visible: parent.text === ""; text: "custom preset name"; color: Theme.fgFaint; anchors.verticalCenter: parent.verticalCenter }
                            }
                        }
                        Btn {
                            label: "SAVE CURRENT"
                            fontSize: 10
                            onClicked: if (Settings.saveCustomPreset(root.customPresetName)) {
                                root.customPresetName = ""
                                customPresetInput.text = ""
                            }
                        }
                        Btn {
                            label: "DELETE"
                            fontSize: 10
                            danger: true
                            confirm: true
                            enabled: root.chosenPreset && root.chosenPreset.custom === true
                            onClicked: if (root.chosenPreset && Settings.deleteCustomPreset(root.chosenPreset.name)) root.presetIndex = 0
                        }
                    }
                }
                Txt {
                    width: rows.width
                    visible: root.aero && root.on("PRESETS") && Settings.presetStatus !== ""
                    text: Settings.presetStatus
                    color: Theme.fgDim
                    font.pixelSize: 10
                }

                LaterPage {
                    width: rows.width
                    here: root.aero && root.on("PRESETS") && root.presetListOpen
                    sourceComponent: Column {
                        spacing: 2
                        Repeater {
                            model: Settings.presets
                            Rectangle {
                                id: presetChoice
                                required property var modelData
                                required property int index
                                visible: !modelData.variantOf || root.presetVariants || modelData.name === Config.presetName
                                width: parent.width
                                height: 30
                                radius: 5
                                color: index === root.presetIndex ? Theme.accent
                                    : (presetChoiceMouse.containsMouse ? Theme.bgAlt : "transparent")
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: presetChoice.modelData.variantOf ? 27 : 9      // a variant sits under its family
                                    anchors.rightMargin: 9
                                    Txt {
                                        Layout.preferredWidth: presetChoice.modelData.variantOf ? 152 : 170
                                        text: (presetChoice.modelData.variantOf ? "↳ " : "") + presetChoice.modelData.name
                                        color: presetChoice.index === root.presetIndex ? Theme.onAccent : Theme.fg
                                        font.bold: true
                                        font.pixelSize: Theme.fontSmall
                                        elide: Text.ElideRight
                                    }
                                    Txt {
                                        Layout.fillWidth: true
                                        text: presetChoice.modelData.about
                                        color: presetChoice.index === root.presetIndex ? Theme.onAccent : Theme.fgDim
                                        font.pixelSize: 10
                                        elide: Text.ElideRight
                                    }
                                }
                                MouseArea {
                                    id: presetChoiceMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        root.presetIndex = presetChoice.index
                                        root.presetListOpen = false
                                    }
                                    onDoubleClicked: {
                                        root.presetIndex = presetChoice.index
                                        Settings.applyPreset(presetChoice.modelData)
                                        root.presetListOpen = false
                                    }
                                }
                            }
                        }
                        Btn {
                            flat: true
                            fontSize: 10
                            label: root.presetVariants ? "Hide the variants" : "Show the variants"
                            onClicked: root.presetVariants = !root.presetVariants
                        }
                    }
                }
                Txt {
                    width: rows.width
                    visible: root.aero && root.on("PRESETS")
                    wrapMode: Text.Wrap
                    color: Theme.fgFaint
                    font.pixelSize: 10
                    text: "every preset is written out in full — applying one always lands on the same desktop, "
                        + "whatever was set before. RESET ALL goes back to config/Config.qml + config/Theme.qml."
                }

                Loader {
                    width: rows.width
                    active: root.on("LOCK")
                    visible: active
                    sourceComponent: Component { LoginTheme {} }
                }
                LaterPage { width: rows.width; here: !root.aero && root.on("PRESETS"); sourceComponent: PresetGallery {} }

                // ----------------------------------------------------------- parts and my changes
                LaterPage { width: rows.width; here: root.on("PARTS"); sourceComponent: PartsPage {} }
                LaterPage { width: rows.width; here: root.on("PANELS"); sourceComponent: PanelsPage {} }
                LaterPage { width: rows.width; here: root.on("DEFAULT APPS"); sourceComponent: DefaultAppsPage {} }
                LaterPage { width: rows.width; here: root.on("TERMINAL APPS"); sourceComponent: TerminalAppsPage {} }
                LaterPage { width: rows.width; here: root.on("PERMISSIONS"); sourceComponent: ConsentsPage {} }
                LaterPage { width: rows.width; here: root.on("DOCK"); sourceComponent: PinsPicker {} }
                Loader { width: rows.width; active: root.on("INPUT"); visible: active; sourceComponent: KeyboardLayouts {} }      // the layouts, by name
                LaterPage { width: rows.width; here: root.on("MY CHANGES"); sourceComponent: ChangesPage {} }
                // starting over, the one thing that forgets the preset too
                LaterPage {
                    width: rows.width
                    here: !root.aero && root.on("MY CHANGES")
                    sourceComponent: Rectangle {
                        implicitHeight: startOver.implicitHeight + 24
                        radius: Theme.radius
                        color: Theme.bgAlt
                        border.width: 1
                        border.color: Theme.lineDim
                        RowLayout {
                            id: startOver
                            x: 14
                            y: 12
                            width: parent.width - 28
                            spacing: 12
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Txt { text: "Start over"; font.pixelSize: Theme.fontNormal }
                                Txt {
                                    Layout.fillWidth: true
                                    text: "Forget every setting, the applied preset included, and go back to the shell's built-in defaults "
                                        + "(config/Config.qml and config/Theme.qml)."
                                    color: Theme.fgDim
                                    font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                                    wrapMode: Text.Wrap
                                }
                            }
                            Btn {
                                label: "Reset everything"
                                danger: true
                                confirm: true
                                enabled: Settings.changedCount > 0
                                onClicked: Settings.resetAll()
                            }
                        }
                    }
                }

                // ----------------------------------------------------------- custom CONTROL blocks
                LaterPage {
                    width: rows.width
                    here: root.on("COMMANDS")
                    sourceComponent: ControlBlockEditor {
                    }
                }

                Loader { width: rows.width; active: root.on("COLORS"); visible: active; sourceComponent: OwnPalettes {} }      // your own, kept by name
                // the catalogue of colour schemes, looked through and installed from here (opened by "Find more…")
                Loader { width: rows.width; active: root.browsingColours && root.on("COLORS"); visible: active
                         sourceComponent: CatalogueBrowser { kind: "colours"; onInstalled: if (schemePage.item) schemePage.item.refresh() } }

                // ----------------------------------------------------------- colour import
                LaterPage {
                    width: rows.width
                    here: root.aero && root.on("COLORS")
                    sourceComponent: Row {
                        spacing: 6
                        Btn { label: "IMPORT KDE SCHEME"; fontSize: 10; onClicked: Settings.importPalette("kde") }
                        Btn { label: "FROM WALLPAPER"; fontSize: 10; onClicked: Themes.fromWallpaper() }
                        Btn { label: root.browsingColours ? "CLOSE THE CATALOGUE" : "FIND MORE…"; fontSize: 10; active: root.browsingColours; onClicked: root.browsingColours = !root.browsingColours }
                        Btn { label: "SCHEMES FOLDER"; fontSize: 10; onClicked: root.openSchemes() }
                        Txt {
                            anchors.verticalCenter: parent.verticalCenter
                            text: Settings.paletteStatus
                            color: Theme.fgDim
                            font.pixelSize: 10
                        }
                    }
                }

                LaterPage {
                    width: rows.width
                    here: !root.aero && root.on("COLORS")
                    sourceComponent: SettingCard {
                        SettingAction {
                            title: "Import a palette"
                            note: Settings.paletteStatus !== "" ? Settings.paletteStatus : "Take the colours from KDE's colour scheme or from the wallpaper"
                            Btn { label: "KDE scheme"; onClicked: Settings.importPalette("kde") }
                            Btn { label: "Wallpaper"; onClicked: Themes.fromWallpaper() }
                        }
                        SettingAction {
                            title: "More colour schemes"
                            note: "Browse the community catalogue; a scheme saved into the schemes folder shows in the list below"
                            Btn { label: root.browsingColours ? "Close the catalogue" : "Find more…"; active: root.browsingColours; onClicked: root.browsingColours = !root.browsingColours }
                            Btn { label: "Schemes folder"; onClicked: root.openSchemes() }
                        }
                    }
                }

                // ----------------------------------------------------------- the desktop picture: the preset's or yours
                LaterPage {
                    width: rows.width
                    here: root.on("WALLPAPER")
                    sourceComponent: SettingCard {
                        SettingAction {
                            title: "Desktop picture"
                            note: Wallpaper.shown === "" ? "None: the desktop shows the preset's background colour"
                                : Wallpaper.shown === Wallpaper.presetPicture ? "The preset's own " + (Wallpaper.scene !== "" ? "living one (" + Config.presetScene : "picture (" + Config.presetWallpaper) + "); a wallpaper you choose replaces it"
                                : "Your own: " + (Wallpaper.scene !== "" ? Wallpaper.scene : Wallpaper.shown).replace(Wallpaper.home, "~")
                            Btn { label: "Open SCRIM"; visible: Scenes.built; onClicked: Panels.setOpen("scrim", true) }
                            Btn {
                                label: "Use the preset's picture"
                                visible: Wallpaper.presetPicture !== "" && Wallpaper.shown !== Wallpaper.presetPicture
                                onClicked: Wallpaper.usePresetPicture(true)
                            }
                            Btn {
                                label: "Use mine"
                                visible: Wallpaper.current !== "" && Wallpaper.shown === Wallpaper.presetPicture
                                onClicked: Wallpaper.usePresetPicture(false)
                            }
                        }
                    }
                }

                // ----------------------------------------------------------- your picture (CONTROL's greeting, the launcher)
                LaterPage {
                    width: rows.width
                    here: root.on("LOOK")
                    sourceComponent: SettingCard {
                        SettingAction {
                            title: "Your picture"
                            note: Avatar.status !== "" ? Avatar.status
                                : Avatar.chosen ? "Your own picture · a copy is kept in the shell's state folder"
                                : Avatar.path !== "" ? "From " + Avatar.path.replace(Avatar.home, "~")
                                : "None yet: your initial stands in. Choose a picture, or set ~/.face"
                            noteColor: Avatar.status !== "" ? Theme.critical : Theme.fgDim
                            AvatarDisc { size: 36; interactive: true; onClicked: Avatar.pick() }
                            Btn { label: "Choose…"; onClicked: Avatar.pick() }
                            Btn { label: "Automatic"; visible: Avatar.chosen; onClicked: Avatar.clear() }
                        }
                    }
                }

                // ----------------------------------------------------------- every icon theme, by its own pictures
                LaterPage {
                    width: rows.width
                    here: root.on("ICONS")
                    sourceComponent: IconThemeGallery {
                        brief: root.aero ? 0 : 6
                    }
                }

                // ----------------------------------------------------------- every KDE colour scheme, as a picture
                LaterPage {
                    id: schemePage
                    width: rows.width
                    here: root.on("COLORS")
                    sourceComponent: KdeSchemeGallery {
                        brief: root.aero ? 0 : 6
                    }
                }

                // ----------------------------------------------------------- colour packs
                LaterPage {
                    width: rows.width
                    here: !root.aero && root.on("THEMES")
                    sourceComponent: Column {
                        spacing: 6
                        Txt { leftPadding: 2; text: "Colour pack"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                        SettingCard {
                            width: parent.width
                            SettingAction {
                                title: Themes.current === "" ? "No pack chosen" : Themes.current
                                note: {
                                    const p = Themes.packs.find(x => x.name === Themes.current)
                                    return Pages.sentence(p ? p.about : "a pack only replaces the colours; shapes, effects and icons stay as they are")
                                }
                                Btn { label: "‹"; onClicked: Themes.next(-1); Accessible.name: "Previous pack" }
                                Btn { label: "›"; onClicked: Themes.next(1); Accessible.name: "Next pack" }
                                SettingCombo {
                                    Layout.preferredWidth: 200
                                    text: Themes.current === "" ? "Choose a pack" : Themes.current
                                    open: root.themeListOpen
                                    onToggled: root.themeListOpen = !root.themeListOpen
                                }
                            }
                            Flow {
                                visible: root.themeListOpen
                                x: 14
                                width: parent.width - 28
                                spacing: 4
                                bottomPadding: 12
                                Repeater {
                                    model: !root.aero && root.on("THEMES") && root.themeListOpen ? Themes.packs : []
                                    Btn {
                                        required property var modelData
                                        label: modelData.name
                                        active: Themes.current === modelData.name
                                        onClicked: { Themes.apply(modelData.name); root.themeListOpen = false }
                                    }
                                }
                            }
                            SettingAction {
                                separator: true
                                title: "Palette from the wallpaper"
                                note: "Make a pack out of the colours of the current wallpaper"
                                Btn { label: "Make palette"; onClicked: Themes.fromWallpaper() }
                            }
                            SettingAction {
                                separator: true
                                title: "Send to applications now"
                                note: Themes.status !== "" ? Pages.sentence(Themes.status) : "Write the colours out to the applications that follow the theme"
                                Btn { label: "Send now"; onClicked: Themes.push() }
                            }
                        }
                        Item { width: 1; height: 2 }
                    }
                }
                LaterPage {
                    width: rows.width
                    here: root.aero && root.on("THEMES")
                    sourceComponent: Column {
                        spacing: 6

                        Btn {
                            label: (Themes.current === "" ? "SELECT COLORSCHEME" : Themes.current) + (root.themeListOpen ? "  ▴" : "  ▾")
                            fontSize: 10
                            active: root.themeListOpen
                            onClicked: root.themeListOpen = !root.themeListOpen
                        }
                        Flow {
                            width: parent.width
                            spacing: 4
                            visible: root.themeListOpen
                            Repeater {
                                model: root.on("THEMES") && root.themeListOpen ? Themes.packs : []
                                Btn {
                                    required property var modelData
                                    label: modelData.name
                                    fontSize: 10
                                    active: Themes.current === modelData.name
                                    onClicked: {
                                        Themes.apply(modelData.name)
                                        root.themeListOpen = false
                                    }
                                }
                            }
                        }
                        Txt {
                            width: parent.width
                            text: {
                                const p = Themes.packs.find(x => x.name === Themes.current)
                                return p ? p.about : "a pack only replaces the colours — geometry, CRT and icons stay as they are"
                            }
                            color: Theme.fgDim
                            font.pixelSize: Theme.fontSmall
                            wrapMode: Text.Wrap
                        }
                        Row {
                            spacing: 6
                            Btn { label: "CYCLE ▸"; fontSize: 10; onClicked: Themes.next(1) }
                            Btn { label: "◂ BACK"; fontSize: 10; onClicked: Themes.next(-1) }
                            Btn { label: "FROM WALLPAPER"; fontSize: 10; onClicked: Themes.fromWallpaper() }
                            Btn { label: "PUSH OUT NOW"; fontSize: 10; onClicked: Themes.push() }
                            Txt {
                                anchors.verticalCenter: parent.verticalCenter
                                text: Themes.status
                                color: Theme.fgFaint
                                font.pixelSize: 10
                            }
                        }
                        Item { width: 1; height: 4 }
                    }
                }

                // ----------------------------------------------------------- wallpapers
                // every image in the folder, the current one framed; click one to use it
                Component {
                    id: wallpaperGrid
                    Flow {
                        width: parent.width
                        spacing: 4
                        Repeater {
                            model: root.group === "WALLPAPER" ? Wallpaper.files : []
                            Rectangle {
                                required property var modelData
                                readonly property bool isCurrent: Wallpaper.current === modelData
                                width: 132
                                height: 80
                                color: Theme.bgAlt
                                border.width: 1
                                border.color: isCurrent ? Theme.accent : (wallMouse.containsMouse ? Theme.line : Theme.lineDim)

                                Image {
                                    anchors.fill: parent
                                    anchors.margins: 2
                                    source: "file://" + modelData
                                    asynchronous: true
                                    cache: true
                                    sourceSize.width: 260
                                    fillMode: Image.PreserveAspectCrop
                                    clip: true
                                }
                                Rectangle {
                                    anchors.bottom: parent.bottom
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.margins: 2
                                    height: 14
                                    color: Theme.alpha(Theme.bg, 0.8)
                                    Txt {
                                        anchors.fill: parent
                                        anchors.leftMargin: 3
                                        verticalAlignment: Text.AlignVCenter
                                        text: String(modelData).split("/").pop()
                                        color: Theme.fg
                                        font.pixelSize: 9
                                        elide: Text.ElideRight
                                    }
                                }
                                MouseArea {
                                    id: wallMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: Wallpaper.set(modelData)
                                }
                            }
                        }
                    }
                }
                LaterPage {
                    width: rows.width
                    here: !root.aero && root.on("WALLPAPER")
                    sourceComponent: SettingCard {
                        SettingAction {
                            title: Wallpaper.current !== "" ? Wallpaper.current.split("/").pop() : "No wallpaper"
                            note: Wallpaper.status !== "" ? Wallpaper.status : Wallpaper.files.length + " images in the folder"
                            Btn { label: "Random"; onClicked: Wallpaper.random() }
                            Btn { label: "Rescan"; onClicked: Wallpaper.refresh() }
                            Btn { label: "Palette from this one"; onClicked: Themes.fromWallpaper() }
                            Btn { label: Config.wallpaperThemeOpposite ? "Contrast: other side" : "Contrast: same side"; active: Config.wallpaperThemeOpposite; onClicked: Settings.set(Settings.schema.find(i => i.key === "wallpaperThemeOpposite"), !Config.wallpaperThemeOpposite) }      // which side the colours take against the picture
                        }
                    }
                }
                LaterPage {
                    width: rows.width
                    here: root.aero && root.on("WALLPAPER")
                    sourceComponent: Column {
                        spacing: 6

                        Row {
                            spacing: 6
                            Btn { label: "RANDOM"; fontSize: 10; onClicked: Wallpaper.random() }
                            Btn { label: "RESCAN"; fontSize: 10; onClicked: Wallpaper.refresh() }
                            Btn { label: "PALETTE FROM THIS ONE"; fontSize: 10; onClicked: Themes.fromWallpaper() }
                            Btn { label: Config.wallpaperThemeOpposite ? "CONTRAST: OTHER SIDE" : "CONTRAST: SAME SIDE"; fontSize: 10; active: Config.wallpaperThemeOpposite; onClicked: Settings.set(Settings.schema.find(i => i.key === "wallpaperThemeOpposite"), !Config.wallpaperThemeOpposite) }      // which side the colours take against the picture
                            Txt {
                                anchors.verticalCenter: parent.verticalCenter
                                text: Wallpaper.files.length + " images  ·  " + (Wallpaper.status || Wallpaper.current.split("/").pop())
                                color: Theme.fgFaint
                                font.pixelSize: 10
                            }
                        }
                        Loader { width: parent.width; active: parent.visible; sourceComponent: wallpaperGrid }
                        Item { width: 1; height: 4 }
                    }
                }

                Loader {
                    width: rows.width
                    active: !root.searching && ["NETWORK", "SOUND", "BLUETOOTH", "DISPLAYS"].indexOf(root.group) >= 0
                    sourceComponent: root.group === "NETWORK" ? networkPage : root.group === "SOUND" ? soundPage : root.group === "DISPLAYS" ? displayPage : bluetoothPage
                    visible: active
                    Component { id: networkPage; NetworkSettings {} }
                    Component { id: soundPage; SoundSettings {} }
                    Component { id: bluetoothPage; BluetoothSettings {} }
                    Component { id: displayPage; DisplaySettings {} }
                }

                LaterPage {
                    width: rows.width
                    here: root.on("PLUGINS")
                    sourceComponent: PluginManager {
                    }
                }

                // ----------------------------------------------------------- the Control Panel's rows (aero)
                Repeater {
                    model: !root.aero ? []
                        : root.searching ? root.matchingSettings
                        : (root.aeroHome || root.group === "PRESETS" || root.group === "SHORTCUTS" || root.group === "PARTS" || root.group === "PANELS" || root.group === "MY CHANGES") ? []
                        : Settings.itemsOf(root.group).filter(i => !i.editorOnly && Settings.shown(i))

                    Rectangle {
                        id: row
                        required property var modelData
                        readonly property var item: modelData
                        enabled: Settings.unmet(item) === ""
                        readonly property bool dirty: Settings.changed(item)
                        readonly property var value: item.type === "icon" && Config.iconStyle !== "theme" ? "@" + Config.iconStyle : item.type === "shellicon" ? (Config.shellIconTheme === "" ? "@kde" : Config.shellIconTheme) : Settings.get(item)
                        readonly property bool modules: item.type === "modules"
                        readonly property bool searchPicker: item.type === "font" || item.type === "icon" || item.type === "shellicon"
                        readonly property var pickerValues: item.type === "icon" ? Settings.iconChoices : item.type === "shellicon" ? Settings.shellIconChoices : Settings.fontFamilies

                        width: rows.width
                        implicitHeight: modules ? modGrid.implicitHeight + 26 : aeroMenu.active ? aeroMenu.implicitHeight : aeroEditor.implicitHeight
                        color: modules ? Theme.bgAlt : "transparent"
                        radius: 8
                        border.width: 0

                        Loader {
                            id: aeroMenu
                            width: parent.width
                            active: row.item.key === "desktopMenuItems"
                            sourceComponent: DesktopMenuEditor {}
                        }
                        Loader {
                            id: aeroEditor
                            width: parent.width
                            active: !row.modules && !aeroMenu.active
                            sourceComponent: Component {
                                AeroSettingRow {
                                    setting: row.item
                                    choices: row.searchPicker ? row.pickerValues : []
                                    value: row.value
                                    dirty: row.dirty
                                    onEdited: nextValue => {
                                        if (row.item.type === "icon") Settings.chooseIcons(nextValue)
                                        else if (row.item.type === "shellicon") Settings.chooseShellIcons(nextValue)
                                        else Settings.set(row.item, nextValue)
                                    }
                                    onResetRequested: Settings.restore(row.item)
                                }
                            }
                        }

                        // --- the bar's module list: one switch per module
                        Column {
                            visible: row.modules
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            anchors.topMargin: 4
                            spacing: 4
                            Txt {
                                text: (row.dirty ? "● " : "") + row.item.label + (Settings.unmet(row.item) !== "" ? "   — " + Settings.unmet(row.item) : "")
                                color: row.dirty ? Theme.fg : Theme.fgDim
                                font.pixelSize: Theme.fontSmall
                            }
                            Flow {
                                id: modGrid
                                width: parent.width - 8
                                spacing: 4
                                Repeater {
                                    model: row.modules ? Settings.modulesFor(row.item) : []
                                    Btn {
                                        required property var modelData
                                        label: modelData.label
                                        fontSize: 10
                                        active: Settings.hasModule(row.item, modelData.key)
                                        onClicked: Settings.toggleModule(row.item, modelData.key)
                                    }
                                }
                            }
                        }
                    }
                }

                // ----------------------------------------------------------- the page's settings, in sections
                // A heading over a card of rows. Settings that came with a preset other than the applied one close the
                // page in a folded "From other presets" section; search results are one section per page.
                Repeater {
                    model: root.pageSections
                    Column {
                        id: section
                        required property var modelData
                        readonly property bool folded: modelData.extra && !root.searching && !root.openExtras[root.group]
                        width: rows.width
                        spacing: 6
                        topPadding: 4

                        Txt {
                            visible: section.modelData.title !== "" && !section.modelData.extra
                            leftPadding: 2
                            text: section.modelData.title
                            color: Theme.fgDim
                            font.pixelSize: Theme.fontSmall
                            font.bold: true
                        }
                        Rectangle {                // the folded section's heading opens and closes it
                            visible: section.modelData.extra
                            width: parent.width
                            implicitHeight: extraHead.implicitHeight + 16
                            radius: Theme.radius
                            color: extraMouse.containsMouse ? Theme.bgRaised : "transparent"
                            border.width: 1
                            border.color: Theme.lineDim
                            RowLayout {
                                id: extraHead
                                x: 14
                                y: 8
                                width: parent.width - 28
                                spacing: 10
                                Txt { text: section.folded ? "▸" : "▾"; color: Theme.fgDim }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1
                                    Txt { text: section.modelData.title + "  (" + section.modelData.items.length + ")"; font.pixelSize: Theme.fontNormal }
                                    Txt {
                                        Layout.fillWidth: true
                                        text: "Settings that came with one particular preset, named on each"
                                        color: Theme.fgDim
                                        font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                                        elide: Text.ElideRight
                                    }
                                }
                            }
                            MouseArea {
                                id: extraMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    const o = Object.assign({}, root.openExtras)
                                    o[root.group] = !o[root.group]
                                    root.openExtras = o
                                }
                            }
                        }
                        Rectangle {
                            visible: !section.folded
                            width: parent.width
                            implicitHeight: cardRows.implicitHeight
                            radius: Theme.radius
                            color: Theme.bgAlt
                            border.width: 1
                            border.color: Theme.lineDim
                            Column {
                                id: cardRows
                                width: parent.width
                                Repeater {
                                    model: section.folded ? [] : section.modelData.items
                                    Column {
                                        required property var modelData
                                        required property int index
                                        width: cardRows.width
                                        Rectangle { visible: index > 0; x: 14; width: parent.width - 28; height: 1; color: Theme.lineDim }
                                        Loader {
                                            width: parent.width
                                            property var setting: modelData
                                            sourceComponent: setting.key === "desktopMenuItems" ? menuEditor : regularEditor
                                            Component { id: menuEditor; DesktopMenuEditor {} }
                                            Component {
                                                id: regularEditor
                                                SettingRow {
                                                    item: parent.setting
                                                    showPreset: section.modelData.extra || root.searching
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                LaterPage {
                    width: rows.width
                    here: !root.aero && root.on("WALLPAPER")
                    sourceComponent: Column {
                        spacing: 6
                        topPadding: 4
                        Txt { leftPadding: 2; text: "In the folder"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                        Loader { width: parent.width; active: parent.visible; sourceComponent: wallpaperGrid }
                    }
                }

                Txt {
                    width: rows.width
                    visible: !root.aero && root.pageSections.length === 0 && (root.searching ? root.pageMatches.length === 0 : Pages.special.indexOf(root.group) < 0)
                    topPadding: 30
                    horizontalAlignment: Text.AlignHCenter
                    text: root.searching ? "Nothing matches “" + root.searchQuery.trim() + "”" : "Nothing to set here in this session"
                    color: Theme.fgDim
                }

                // ----------------------------------------------------------- shortcuts
                LaterPage {
                    width: rows.width
                    here: root.on("SHORTCUTS")
                    sourceComponent: Item {
                        implicitHeight: visible ? (root.aero ? keys.implicitHeight : ownKeys.implicitHeight) : 0
                        focus: root.capturing !== -1

                        Keys.onPressed: ev => {
                            if (root.capturing === -1) return
                            if (ev.key === Qt.Key_Escape) { root.capturing = -1; ev.accepted = true; return }
                            const combo = root.keyName(ev)
                            if (combo !== "") root.captured(combo)
                            ev.accepted = true
                        }
                        onVisibleChanged: if (!visible) root.capturing = -1

                        // outside the Control Panel: your bindings as rows (what it does, then its keys), and a row to add one
                        Column {
                            id: ownKeys
                            visible: !root.aero
                            width: parent.width
                            spacing: 6

                            SettingCard {
                                width: parent.width
                                SettingAction {
                                    visible: Shortcuts.binds.length === 0
                                    title: "No shortcuts of your own yet"
                                    note: "Add one below"
                                }
                                Repeater {
                                    model: root.aero ? [] : Shortcuts.binds
                                    Column {
                                        required property var modelData
                                        required property int index
                                        width: parent.width
                                        SettingAction {
                                            separator: index > 0
                                            title: Pages.sentence(Shortcuts.actionLabel(modelData.action))
                                            Btn {
                                                label: root.capturing === index ? "Press keys…" : modelData.key
                                                active: root.capturing === index
                                                Accessible.name: "Change the keys of " + Shortcuts.actionLabel(modelData.action)
                                                onClicked: { root.captureHint = ""; root.capturing = index; capture.forceActiveFocus() }
                                            }
                                            Btn {
                                                label: "Action ▾"
                                                flat: true
                                                active: root.picking === index
                                                onClicked: root.picking = root.picking === index ? -3 : index
                                            }
                                            Btn {
                                                label: "✕"
                                                flat: true
                                                danger: true
                                                Accessible.name: "Remove"
                                                onClicked: Shortcuts.removeAt(index)
                                            }
                                        }
                                        ActionPicker {
                                            x: 14
                                            width: parent.width - 28
                                            visible: root.picking === index
                                            onPicked: a => { Shortcuts.setAction(index, a); root.picking = -3 }
                                        }
                                        Item { width: 1; height: root.picking === index ? 10 : 0 }
                                    }
                                }
                            }

                            Txt { leftPadding: 2; topPadding: 6; text: "Add a shortcut"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                            SettingCard {
                                width: parent.width
                                SettingAction {
                                    title: Pages.sentence(Shortcuts.actionLabel(root.pendingAction))
                                    note: root.pendingKey !== "" ? "On " + root.pendingKey : "Choose what it does, then press Set keys and the keys"
                                    Btn {
                                        label: "Action ▾"
                                        flat: true
                                        active: root.picking === -2
                                        onClicked: root.picking = root.picking === -2 ? -3 : -2
                                    }
                                    Btn {
                                        label: root.capturing === -2 ? "Press keys…" : (root.pendingKey || "Set keys")
                                        active: root.capturing === -2
                                        onClicked: { root.captureHint = ""; root.capturing = -2; capture.forceActiveFocus() }
                                    }
                                    Btn {
                                        label: "Add"
                                        enabled: root.pendingKey !== ""
                                        onClicked: { Shortcuts.add(root.pendingKey, root.pendingAction); root.pendingKey = "" }
                                    }
                                }
                                ActionPicker {
                                    x: 14
                                    width: parent.width - 28
                                    visible: root.picking === -2
                                    onPicked: a => { root.pendingAction = a; root.picking = -3 }
                                }
                                Item { width: 1; height: root.picking === -2 ? 10 : 0 }
                            }

                            Txt {
                                width: parent.width
                                visible: root.captureHint !== ""
                                wrapMode: Text.Wrap
                                text: root.captureHint
                                color: Theme.amber
                                font.pixelSize: Theme.fontSmall
                            }
                            Txt {
                                width: parent.width
                                wrapMode: Text.Wrap
                                color: Theme.fgFaint
                                font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                                text: (Compositor.nativeSession
                                    ? "They are written into the compositor's generated key bindings, next to the session's own keys, "
                                    : "They are registered in KWin (System Settings → Shortcuts → KWin shows them too) by a small generated script, ")
                                    + "so they work everywhere, not only over the shell."
                                    + (Shortcuts.status !== "" ? "  " + (Compositor.nativeSession ? "labwc: " : "KWin: ") + Shortcuts.status : "")
                            }
                        }

                        Column {
                            id: keys
                            visible: root.aero
                            width: parent.width
                            spacing: 4

                            Txt {
                                width: parent.width
                                wrapMode: Text.Wrap
                                color: Theme.fgDim
                                font.pixelSize: Theme.fontSmall
                                text: Compositor.nativeSession
                                    ? "your own global shortcuts. They are written into the compositor's generated key bindings, next to "
                                    + "the session's own keys, so they work everywhere, not only over the shell."
                                    : "your own global shortcuts. They are registered in KWin (System Settings → Shortcuts → KWin "
                                    + "shows them too) by a small generated script, so they work everywhere, not only over the shell."
                            }

                            // --- new binding
                            Rectangle {
                                width: parent.width
                                implicitHeight: 32
                                color: Theme.bgAlt
                                border.width: 1
                                border.color: Theme.lineDim

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 4
                                    spacing: 6
                                    Btn {
                                        label: root.capturing === -2 ? "PRESS KEYS…" : (root.pendingKey || "SET KEY")
                                        fontSize: 10
                                        active: root.capturing === -2
                                        onClicked: { root.captureHint = ""; root.capturing = -2; capture.forceActiveFocus() }
                                    }
                                    Btn {
                                        Layout.fillWidth: true
                                        label: Shortcuts.actionLabel(root.pendingAction)
                                        fontSize: 10
                                        onClicked: root.picking = root.picking === -2 ? -3 : -2
                                    }
                                    Btn {
                                        label: "ADD"
                                        fontSize: 10
                                        enabled: root.pendingKey !== ""
                                        onClicked: {
                                            Shortcuts.add(root.pendingKey, root.pendingAction)
                                            root.pendingKey = ""
                                        }
                                    }
                                }
                            }

                            // --- action picker for the new binding
                            ActionPicker {
                                width: parent.width
                                visible: root.picking === -2
                                onPicked: a => { root.pendingAction = a; root.picking = -3 }
                            }

                            // --- existing bindings
                            Repeater {
                                model: root.aero ? Shortcuts.binds : []
                                Column {
                                    required property var modelData
                                    required property int index
                                    width: keys.width
                                    spacing: 2

                                    Rectangle {
                                        width: parent.width
                                        implicitHeight: 28
                                        color: "transparent"
                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.rightMargin: 4
                                            spacing: 6
                                            Btn {
                                                label: root.capturing === index ? "PRESS KEYS…" : modelData.key
                                                fontSize: 10
                                                active: root.capturing === index
                                                onClicked: { root.capturing = index; capture.forceActiveFocus() }
                                            }
                                            Btn {
                                                Layout.fillWidth: true
                                                label: Shortcuts.actionLabel(modelData.action)
                                                fontSize: 10
                                                onClicked: root.picking = root.picking === index ? -3 : index
                                            }
                                            Btn { label: "✕"; fontSize: 10; danger: true; onClicked: Shortcuts.removeAt(index) }
                                        }
                                    }
                                    ActionPicker {
                                        width: parent.width
                                        visible: root.picking === index
                                        onPicked: a => { Shortcuts.setAction(index, a); root.picking = -3 }
                                    }
                                }
                            }

                            Txt {
                                width: parent.width
                                visible: root.captureHint !== ""
                                wrapMode: Text.Wrap
                                text: root.captureHint
                                color: Theme.amber
                                font.pixelSize: Theme.fontSmall
                            }
                            Txt {
                                width: parent.width
                                visible: Shortcuts.status !== ""
                                text: (Compositor.nativeSession ? "labwc: " : "kwin: ") + Shortcuts.status
                                color: Theme.fgFaint
                                font.pixelSize: 10
                            }
                        }

                        Item { id: capture; anchors.fill: parent; focus: true }
                    }
                }

                Item { width: 1; height: 6 }

                Txt {
                    width: rows.width
                    visible: root.aero && !root.searching && root.pageNote !== ""
                    wrapMode: Text.Wrap
                    color: Theme.fgFaint
                    font.pixelSize: 10
                    text: root.pageNote
                }
                Txt {
                    width: rows.width
                    visible: root.aero ? root.searching || (!root.aeroHome && root.group !== "PERMISSIONS" && root.group !== "TERMINAL APPS") : root.on("MY CHANGES")
                    wrapMode: Text.Wrap
                    color: Theme.fgFaint
                    font.pixelSize: root.aero ? 10 : Math.max(9, Theme.fontSmall - 1)
                    text: root.aero ? "changes apply immediately and live in " + Quickshell.statePath("settings.json")
                        + "  ·  anything not listed here is still in config/Config.qml and config/Theme.qml"
                        : "Changes apply at once and are kept in " + Quickshell.statePath("settings.json").replace(Quickshell.env("HOME") + "/", "~/")
                }
                Item { width: 1; height: 8 }
            }

            // where the page is scrolled to (not in aero)
            Rectangle {
                visible: !root.aero && settingsScroll.visibleArea.heightRatio < 1
                parent: settingsScroll
                x: settingsScroll.width - 4
                y: settingsScroll.visibleArea.yPosition * settingsScroll.height
                z: 2
                width: 3
                height: Math.max(24, settingsScroll.visibleArea.heightRatio * settingsScroll.height)
                radius: 1.5
                color: Theme.alpha(Theme.fg, settingsScroll.moving ? 0.45 : 0.22)
            }
        }
    }
}

