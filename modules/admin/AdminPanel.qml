// AdminPanel.qml — YaST-style admin panel:
//   top:    resource usage
//   left:   categories (1-9, [ ])
//   center: category objects + actions (F1..F8 act on the selected row), or raw text (fastfetch)
//   right:  two native QMLTermWidget PTYs behind LOG / SHELL tabs:
//             LOG   every GUI action runs here, visibly (sudo prompts work)
//             SHELL yours, for anything the GUI does not cover
//   every divider and the panel edges can be dragged; sizes are remembered
//   bottom: key legend, YaST style
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import Quickshell.Io
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]

    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: Ui.admin && !Ui.authPending   // steps aside while a password dialog is open

    WlrLayershell.namespace: "zoria-admin"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: visible ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    // ------------------------------------------------------------------ layout (resizable, remembered)
    readonly property var defaults: ({ cardW: 1600, cardH: 940, catW: 190, rightFrac: 0.42 })
    property real cardW: defaults.cardW
    property real cardH: defaults.cardH
    property real catW: defaults.catW
    property real rightFrac: defaults.rightFrac
    property bool dragging: false        // a splitter or an edge is being dragged

    function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)) }
    // the limits of the dividers, one place for dragging and for showing: what is dragged is what is seen
    function catFit(w) { return clamp(w, 130, Math.max(130, Math.min(360, body.width * 0.22))) }
    function rightFit(frac) {
        const lo = Math.max(0.18, Math.min(0.5, 270 / Math.max(1, body.avail)))         // room for the shells' tabs and buttons
        return clamp(frac, lo, 0.78)
    }
    function applyLayout(t) {
        try {
            const o = JSON.parse(t)
            for (const k in defaults) if (typeof o[k] === "number" && isFinite(o[k])) root[k] = o[k]
        } catch (e) {}
    }
    function saveLayout() {
        layoutFile.setText(JSON.stringify({ cardW: Math.round(cardW), cardH: Math.round(cardH), catW: Math.round(catW),
            rightFrac: Number(rightFrac.toFixed(3)) }, null, 2) + "\n")
    }
    function resetLayout(keys) {
        for (const k of keys) root[k] = defaults[k]
        saveLayout()
    }
    function dragStart() { dragging = true }
    function dragEnd() { dragging = false; saveLayout() }

    FileView {
        id: layoutFile
        path: Quickshell.statePath("admin-layout.json")
        printErrors: false
        onLoaded: root.applyLayout(layoutFile.text())
    }

    // ------------------------------------------------------------------ embedded shells
    readonly property bool shellsActive: visible && AdminTerm.available

    function focusPanel() {
        filterInput.focus = false
        filterInput.deselect()
        panelKeySink.forceActiveFocus()
    }
    function focusFilter() {
        if (Admin.textView || Admin.customView) return
        filterInput.forceActiveFocus()
        filterInput.selectAll()
    }
    function toggleInputMode() {
        if (embeddedTerminal.terminalFocused || filterInput.activeFocus) focusPanel()
        else showShell(AdminTerm.session)
    }
    function showShell(name) {
        // Clicking the selected tab again returns keyboard control to the
        // admin browser without destroying either PTY or its scrollback.
        if (AdminTerm.session === name && embeddedTerminal.terminalFocused) {
            focusPanel()
            return
        }
        AdminTerm.switchTo(name)
        AdminTerm.tty.focus()
    }
    function activateRowShortcut(i) {
        const btn = rowRepeater.itemAt(i)
        if (btn) btn.activate()
    }
    function activateGlobalShortcut(i) {
        const btn = globalRepeater.itemAt(i)
        if (btn) btn.activate()
    }

    mask: Region { item: maskArea }
    Item { id: maskArea; anchors.fill: parent }

    function closeWithEscape() {
        Ui.admin = false
        if (AdminTerm.available) AdminTerm.exitIdle()
    }

    property bool started: false
    onVisibleChanged: {
        if (!visible) return
        if (!started) {
            started = true
            Admin.write("info", "# zoria sysadmin — every command shows up here")
            Admin.selectCategory(0)
        } else if (!Admin.pane.rootQuery && Admin.paneAvailable) {
            Admin.reload(true)
        }
        // The keyboard starts in the panel: its keys are the ones written along the bottom. Who opens it for the shell
        // (the launcher's :tty and :update) asks for the shell's focus itself, after this. Back from a password dialog
        // the keyboard stays where it was.
        if (!opened) root.focusPanel()
        opened = true
    }
    property bool opened: false
    Connections { target: Ui; function onAdminChanged() { if (!Ui.admin) root.opened = false } }

    // Window-wide shortcuts keep working while QMLTermWidget owns focus.
    Shortcut { sequence: "Escape"; enabled: root.visible; onActivated: root.closeWithEscape() }
    Shortcut { sequence: "Ctrl+R"; enabled: root.visible; onActivated: Admin.reload(false) }
    Shortcut { sequence: "Ctrl+F"; enabled: root.visible && !Admin.textView && !Admin.customView; onActivated: root.focusFilter() }
    Shortcut { sequence: "Ctrl+T"; enabled: root.visible && root.shellsActive; onActivated: root.showShell(AdminTerm.session === "log" ? "user" : "log") }
    Shortcut { sequence: "Alt+P"; enabled: root.visible && root.shellsActive; onActivated: root.toggleInputMode() }
    Shortcut { sequence: "Alt+L"; enabled: root.visible && root.shellsActive; onActivated: root.showShell("log") }
    Shortcut { sequence: "Alt+S"; enabled: root.visible && root.shellsActive; onActivated: root.showShell("user") }
    Shortcut { sequence: "Ctrl+Left"; enabled: root.visible && Admin.views.length > 1; onActivated: Admin.selectView((Admin.viewIndex + Admin.views.length - 1) % Admin.views.length) }
    Shortcut { sequence: "Ctrl+Right"; enabled: root.visible && Admin.views.length > 1; onActivated: Admin.selectView((Admin.viewIndex + 1) % Admin.views.length) }
    Shortcut { sequence: "Ctrl+C"; enabled: root.visible && root.shellsActive && embeddedTerminal.terminalFocused; onActivated: AdminTerm.interrupt() }
    Shortcut { sequence: "Ctrl+L"; enabled: root.visible && root.shellsActive && embeddedTerminal.terminalFocused; onActivated: AdminTerm.clear() }

    Connections {
        target: AdminTerm
        function onPanelFocusRequested() { root.focusPanel() }
    }

    Instantiator {
        model: Math.min(12, Admin.rowActions.length)
        delegate: Shortcut {
            required property int index
            sequence: "F" + (index + 1)
            enabled: root.visible
            onActivated: root.activateRowShortcut(index)
        }
    }
    Instantiator {
        model: Math.min(9, Admin.globalActions.length)
        delegate: Shortcut {
            required property int index
            sequence: "Alt+" + (index + 1)
            enabled: root.visible
            onActivated: root.activateGlobalShortcut(index)
        }
    }

    HolePaint {
        anchors.fill: parent
        color: Theme.scrim
        holes: []
        MouseArea { anchors.fill: parent; onClicked: Ui.admin = false }
    }

    Box {
        ceremonial: true
        id: card
        TapHandler {
            onTapped: {
                if (!filterInput.activeFocus) return
                const p = filterInput.mapFromItem(card, point.position.x, point.position.y)
                if (p.x < 0 || p.y < 0 || p.x > filterInput.width || p.y > filterInput.height)
                    root.focusPanel()
            }
        }
        anchors.centerIn: parent
        width: Math.min(parent.width - 24, Math.max(960, root.cardW))
        height: Math.min(parent.height - 24, Math.max(560, root.cardH))
        brackets: false
        radius: 12
        border.width: Theme.border
        border.color: Theme.lineDim
        color: "transparent"
        HolePaint {
            anchors.fill: parent
            anchors.margins: Theme.border
            color: Theme.bg
            holes: []
        }

        MouseArea { anchors.fill: parent; onClicked: root.focusPanel() }

        Crt {
            anchors.fill: parent
            z: 50
            holes: []
            running: root.visible
        }

        // ---- panel edges and corners: drag to resize (the panel stays centered)
        Repeater {
            model: ["l", "r", "t", "b", "tl", "tr", "bl", "br"]
            MouseArea {
                id: edge
                required property string modelData
                readonly property bool hl: modelData.indexOf("l") >= 0
                readonly property bool hr: modelData.indexOf("r") >= 0
                readonly property bool ht: modelData.indexOf("t") >= 0
                readonly property bool hb: modelData.indexOf("b") >= 0
                readonly property bool corner: modelData.length === 2
                readonly property int grip: corner ? 16 : 10
                z: 70
                x: hl ? -grip / 2 : hr ? card.width - grip / 2 : 12
                y: ht ? -grip / 2 : hb ? card.height - grip / 2 : 12
                width: (hl || hr) ? grip : card.width - 24
                height: (ht || hb) ? grip : card.height - 24
                hoverEnabled: true
                preventStealing: true
                cursorShape: corner ? ((modelData === "tl" || modelData === "br") ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor)
                                    : ((hl || hr) ? Qt.SizeHorCursor : Qt.SizeVerCursor)
                property point origin
                property real startW: 0
                property real startH: 0
                onPressed: m => {
                    origin = mapToItem(null, m.x, m.y)
                    startW = card.width
                    startH = card.height
                    root.dragStart()
                }
                onPositionChanged: m => {
                    if (!pressed) return
                    const p = mapToItem(null, m.x, m.y)
                    // centered panel: moving one edge by d changes the size by 2d
                    if (hl || hr) root.cardW = root.clamp(startW + (hr ? 2 : -2) * (p.x - origin.x), 960, root.width - 24)
                    if (ht || hb) root.cardH = root.clamp(startH + (hb ? 2 : -2) * (p.y - origin.y), 560, root.height - 24)
                }
                onReleased: root.dragEnd()
                onCanceled: root.dragEnd()
                onDoubleClicked: root.resetLayout(["cardW", "cardH"])
            }
        }

        FocusScope {
            id: keys
            anchors.fill: parent
            focus: true

            // A dedicated focus target outside both terminal widgets. Focusing
            // the FocusScope itself restored its last sub-focus (the shell).
            Item {
                id: panelKeySink
                width: 0
                height: 0
            }

            // category by number: "4" jumps after a short pause, "1" "3" typed quickly = 13
            QtObject {
                id: digits
                property string buffer: ""
                function push(d) {
                    buffer += String(d)
                    const n = Number(buffer)
                    if (buffer.length >= 2 || n * 10 > Admin.categories.length) commit()
                    else digitTimer.restart()
                }
                function commit() {
                    digitTimer.stop()
                    const n = Number(buffer)
                    buffer = ""
                    if (n >= 1 && n <= Admin.categories.length) Admin.selectCategory(n - 1)
                }
            }
            Timer { id: digitTimer; interval: 450; onTriggered: digits.commit() }

            Keys.onPressed: ev => {
                const rowActs = Admin.rowActions
                if (ev.key === Qt.Key_Escape) { if (Admin.prompt) Admin.cancelPrompt(); else root.closeWithEscape() }
                else if (ev.key === Qt.Key_Down) Admin.moveRow(1)
                else if (ev.key === Qt.Key_Up) Admin.moveRow(-1)
                else if (ev.key === Qt.Key_PageDown) Admin.moveRow(15)
                else if (ev.key === Qt.Key_PageUp) Admin.moveRow(-15)
                else if (ev.key === Qt.Key_Home) Admin.rowIndex = 0
                else if (ev.key === Qt.Key_End) Admin.rowIndex = Math.max(0, Admin.filtered.length - 1)
                else if (ev.key === Qt.Key_Tab || ev.key === Qt.Key_Backtab) {
                    const backwards = ev.key === Qt.Key_Backtab || (ev.modifiers & Qt.ShiftModifier)
                    if (Admin.views.length > 1)
                        Admin.selectView((Admin.viewIndex + (backwards ? Admin.views.length - 1 : 1)) % Admin.views.length)
                }
                else if (ev.key === Qt.Key_T && (ev.modifiers & Qt.ControlModifier)) root.showShell(AdminTerm.session === "log" ? "user" : "log")
                else if (ev.key === Qt.Key_Right && (ev.modifiers & Qt.ControlModifier)) Admin.selectView((Admin.viewIndex + 1) % Admin.views.length)
                else if (ev.key === Qt.Key_Left && (ev.modifiers & Qt.ControlModifier)) Admin.selectView((Admin.viewIndex + Admin.views.length - 1) % Admin.views.length)
                else if (ev.key === Qt.Key_Slash && !Admin.textView && !Admin.customView) root.focusFilter()
                else if (ev.key === Qt.Key_R && (ev.modifiers & Qt.ControlModifier)) Admin.reload(false)
                else if (ev.key >= Qt.Key_0 && ev.key <= Qt.Key_9) digits.push(ev.key - Qt.Key_0)
                else if (ev.key === Qt.Key_BracketRight) Admin.selectCategory((Admin.catIndex + 1) % Admin.categories.length)
                else if (ev.key === Qt.Key_BracketLeft) Admin.selectCategory((Admin.catIndex + Admin.categories.length - 1) % Admin.categories.length)
                else if (ev.key >= Qt.Key_F1 && ev.key <= Qt.Key_F12) {
                    const btn = rowRepeater.itemAt(ev.key - Qt.Key_F1)
                    if (btn) btn.activate()
                }
                else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) {
                    const ro = rowActs.find(a => a.ro)
                    if (ro) Admin.trigger(ro, true)
                }
                else return
                ev.accepted = true
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Theme.pad + 2
                spacing: Theme.gap

                // ---------------------------------------------------- header
                RowLayout {
                    Layout.fillWidth: true
                    Txt {
                        text: "SYSADMIN"
                        font.family: Theme.font
                        font.pixelSize: 20
                        font.bold: true
                    }
                    TypeText {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        content: (Theme.tonal ? "" : "//  ") + Admin.cat.label + (Admin.views.length > 1 ? " / " + Admin.pane.label : "")
                            + (Admin.info !== "" ? "  ·  " + Admin.info : "")
                            + (Admin.loading ? "  [ ... ]" : "")
                        color: Theme.fgDim
                        font.family: Theme.font
                        font.pixelSize: Theme.fontNormal
                    }
                    Btn {
                        label: (embeddedTerminal.terminalFocused ? "MODE: SHELL" : "MODE: PANEL") + "  Alt+P"
                        rounded: true
                        active: !embeddedTerminal.terminalFocused
                        quiet: embeddedTerminal.terminalFocused
                        onClicked: root.toggleInputMode()
                    }
                    Btn {
                        visible: Nox.offered("sysadmin") && !Admin.customView
                        label: "ASK NOX"; rounded: true; quiet: true
                        onClicked: Nox.aboutView(Admin.pane.label || Admin.cat.label || "view",
                                                 Admin.textView ? Admin.text : Admin.filtered.slice(0, 200).map(r => r.cells.join("  |  ")).join("\n"))
                    }
                    Btn { label: "REFRESH  ^R"; rounded: true; quiet: true; onClicked: Admin.reload(false) }
                    Btn { label: "CLOSE  ESC"; rounded: true; quiet: true; onClicked: root.closeWithEscape() }
                }

                ResourceStrip {
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: 78
                    Layout.maximumHeight: 78
                }

                // ---------------------------------------------------- columns (drag the dividers)
                Item {
                    id: body
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    readonly property int sash: 9
                    readonly property real catWidth: root.catFit(root.catW)
                    readonly property real avail: Math.max(0, width - catWidth - 2 * sash)
                    readonly property real rightWidth: avail * root.rightFit(root.rightFrac)
                    readonly property real centerWidth: Math.max(0, avail - rightWidth)

                    // categories
                    Rectangle {
                        x: 0
                        width: body.catWidth
                        height: body.height
                        radius: 8
                        color: Theme.bgAlt
                        border.width: 0
                        border.color: Theme.lineDim

                        Flickable {
                            anchors.fill: parent
                            anchors.margins: 6
                            clip: true
                            contentHeight: catColumn.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                        Column {
                            id: catColumn
                            width: parent.width
                            spacing: 2
                            Repeater {
                                model: Admin.categories
                                Rectangle {
                                    id: catItem
                                    required property var modelData
                                    required property int index
                                    readonly property bool sel: index === Admin.catIndex
                                    width: parent.width
                                    height: 32
                                    radius: 7
                                    color: sel ? Theme.accent : (catMouse.containsMouse ? Theme.bgRaised : "transparent")
                                    Txt {
                                        anchors.left: parent.left
                                        anchors.leftMargin: 8
                                        anchors.right: parent.right; anchors.rightMargin: 24
                                        anchors.verticalCenter: parent.verticalCenter
                                        elide: Text.ElideRight
                                        text: String(catItem.index + 1) + "   " + catItem.modelData.label
                                        color: catItem.sel ? Theme.onAccent : Theme.fg
                                        font.bold: catItem.sel
                                        font.family: Theme.font
                                        font.pixelSize: Theme.fontNormal
                                    }
                                    MouseArea {
                                        id: catMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: { Admin.selectCategory(catItem.index); root.focusPanel() }
                                    }
                                }
                            }
                        }
                        }
                    }

                    Splitter {
                        x: body.catWidth
                        width: body.sash
                        height: body.height
                        vertical: true
                        property real start: 0
                        onStarted: { start = body.catWidth; root.dragStart() }
                        onDragged: d => root.catW = root.catFit(start + d)
                        onFinished: root.dragEnd()
                        onReset: root.resetLayout(["catW"])
                    }

                    // objects + actions
                    ColumnLayout {
                        x: body.catWidth + body.sash
                        width: body.centerWidth
                        height: body.height
                        spacing: 6

                        // view tabs (categories with several views)
                        Flow {
                            Layout.fillWidth: true
                            visible: Admin.views.length > 1
                            spacing: 4
                            Repeater {
                                model: Admin.views
                                Btn {
                                    required property var modelData
                                    required property int index
                                    label: modelData.label
                                    active: index === Admin.viewIndex
                                    rounded: true
                                    quiet: index !== Admin.viewIndex
                                    opacity: Admin.available(modelData) ? 1.0 : 0.4
                                    onClicked: { Admin.selectView(index); root.focusPanel() }
                                }
                            }
                        }

                        // filter (tables only)
                        RowLayout {
                            Layout.fillWidth: true
                            visible: !Admin.textView && !Admin.customView
                            spacing: 6
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 26
                                color: Theme.bgAlt
                                radius: 8
                                border.width: filterInput.activeFocus ? 1 : 0
                                border.color: filterInput.activeFocus ? Theme.line : Theme.lineDim
                                Row {
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
                                    spacing: 6
                                    Txt { text: "/"; color: Theme.fgDim; height: parent.height; font.pixelSize: Theme.fontSmall }
                                    TextInput {
                                        id: filterInput
                                        width: Math.max(40, parent.width - 116)
                                        height: parent.height
                                        verticalAlignment: TextInput.AlignVCenter
                                        color: Theme.fg
                                        font.family: Theme.font
                                        font.pixelSize: Theme.fontSmall
                                        text: Admin.filter
                                        onTextEdited: { Admin.filter = text; Admin.rowIndex = 0 }
                                        Keys.onPressed: ev => {
                                            if (ev.key === Qt.Key_Escape || ev.key === Qt.Key_Return || ev.key === Qt.Key_Down || ev.key === Qt.Key_Tab) {
                                                root.focusPanel(); ev.accepted = true
                                            }
                                        }
                                        Txt {
                                            visible: parent.text === "" && !parent.activeFocus
                                            text: "filter…"
                                            color: Theme.fgFaint
                                            height: parent.height
                                            font.pixelSize: Theme.fontSmall
                                        }
                                    }
                                    Btn {
                                        width: 88
                                        height: parent.height
                                        label: filterInput.activeFocus ? "DONE ↵" : "FILTER ^F"
                                        onClicked: {
                                            if (filterInput.activeFocus) root.focusPanel()
                                            else root.focusFilter()
                                        }
                                    }
                                }
                            }
                            Txt {
                                text: Admin.filtered.length + " / " + Admin.rows.length
                                color: Theme.fgDim
                                font.pixelSize: Theme.fontSmall
                            }
                        }

                        DiagView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: Admin.pane.view === "diag"
                        }

                        AdminTable {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: !Admin.textView && !Admin.customView
                            onActivated: {
                                const ro = Admin.rowActions.find(a => a.ro)
                                if (ro) Admin.trigger(ro, true)
                            }
                        }

                        // raw text view (fastfetch) — centered and scaled to fill the pane
                        Rectangle {
                            id: textPane
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: Admin.textView
                            radius: 8
                            color: Theme.bgAlt
                            border.width: 0

                            readonly property string content: Admin.loading && Admin.text === "" ? "loading…" : Admin.text
                            // the colours of the output (a preset's fetch logo, fastfetch's keys): SGR only, the rest goes
                            readonly property string coloured: Admin.loading && Admin.text === "" ? "loading…" : (Admin.textAnsi || Admin.text)
                            readonly property var basic: [Theme.fgDim, Theme.critical, "#6dbb7a", Theme.amber, "#6c9bd2", "#b07cc6", "#5ab8b8", Theme.fg]
                            function sgr(params, cur) {
                                const p = params === "" ? [0] : params.split(";").map(Number)
                                for (let i = 0; i < p.length; i++) {
                                    const v = p[i]
                                    if (v === 0 || v === 39 || isNaN(v)) cur = ""
                                    else if (v === 38 && p[i + 1] === 2) { cur = Qt.rgba((p[i + 2] || 0) / 255, (p[i + 3] || 0) / 255, (p[i + 4] || 0) / 255, 1).toString(); i += 4 }
                                    else if (v === 38 && p[i + 1] === 5) { const n = p[i + 2] || 0; cur = n < 16 ? String(basic[n % 8]) : ""; i += 2 }
                                    else if (v >= 30 && v <= 37) cur = String(basic[v - 30])
                                    else if (v >= 90 && v <= 97) cur = String(basic[v - 90])
                                }
                                return cur
                            }
                            // each line as its letters with their colour ("" is the panel's own)
                            readonly property var inked: {
                                const out = []
                                let cur = ""
                                for (const line of coloured.split("\n")) {
                                    const row = []
                                    const re = /\x1b\[([0-9;?]*)([A-Za-z])/g
                                    let last = 0, m
                                    const put = t => { for (const ch of t) row.push({ ch: ch, ink: cur }) }
                                    while ((m = re.exec(line)) !== null) {
                                        put(line.slice(last, m.index))
                                        if (m[2] === "m") cur = sgr(m[1], cur)
                                        last = re.lastIndex
                                    }
                                    put(line.slice(last))
                                    out.push(row)
                                }
                                return out
                            }

                            // A terminal's grid, not flowing text (the user, 2026-12-10: fastfetch came apart): an icon or
                            // a CJK letter comes from another font with another width, and every column after it slid.
                            // Each character is put in its own cell, a wide one (CJK, full-width forms) in two.
                            readonly property var lines: content.split("\n")
                            function wide(c) {
                                return (c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0xA4CF) || (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0xF900 && c <= 0xFAFF)
                                    || (c >= 0xFE30 && c <= 0xFE4F) || (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x1F300 && c <= 0x1FAFF)
                            }
                            function cellsOf(line) { let n = 0; for (const ch of line) n += wide(ch.codePointAt(0)) ? 2 : 1; return n }
                            readonly property int cols: lines.reduce((n, l) => Math.max(n, cellsOf(l)), 1)
                            // one cell, measured on real text (ten letters, for the fraction): at the base size and as shown
                            Text { id: cell; visible: false; text: "MMMMMMMMMM"; font.family: textPane.face; font.pixelSize: textPane.fittedSize; textFormat: Text.PlainText }
                            readonly property real cw: cell.implicitWidth / 10
                            readonly property real lh: Math.ceil(cell.implicitHeight)
                            // the largest size whose cells fit, tried size by size: a terminal font need not grow evenly
                            // (a pixel font jumps from 6 px a letter at 12 to 8 at 13), so one measured size cannot stand for all
                            Repeater {
                                id: sizes
                                model: 21
                                Text { required property int index; visible: false; text: "MMMMMMMMMM"; font.family: Theme.terminalFont; font.pixelSize: 6 + index; textFormat: Text.PlainText }
                            }
                            // when even the smallest size of the terminal font is too wide (a pixel font has a floor), a
                            // plain monospace face takes over, which does get smaller
                            Repeater {
                                id: monoSizes
                                model: 21
                                Text { required property int index; visible: false; text: "MMMMMMMMMM"; font.family: "monospace"; font.pixelSize: 6 + index; textFormat: Text.PlainText }
                            }
                            function largest(rep) {
                                let best = 0
                                for (let i = 0; i < rep.count; i++) {
                                    const t = rep.itemAt(i)
                                    if (t && cols * t.implicitWidth / 10 <= width - 36 && lines.length * Math.ceil(t.implicitHeight) <= height - 36) best = 6 + i
                                }
                                return best
                            }
                            readonly property int termFit: largest(sizes)
                            readonly property bool plainFace: Admin.pane.align !== "left" && termFit === 0
                            readonly property string face: plainFace ? "monospace" : Theme.terminalFont
                            readonly property int fittedSize: Admin.pane.align === "left" ? Math.max(10, Math.min(15, termFit || 10))
                                : plainFace ? Math.max(6, largest(monoSizes)) : termFit
                            // the text as pieces with a place on the grid: a run of plain letters is one piece (the terminal
                            // font keeps its own columns), anything else (an icon, a braille dot of the picture, a CJK letter)
                            // is a piece of its own, centred in its cell or its two
                            readonly property var pieces: {
                                const out = []
                                for (let r = 0; r < inked.length; r++) {
                                    let col = 0, run = "", at = 0, runInk = ""
                                    const flush = () => { if (run.trim() !== "") out.push({ r: r, c: at, t: run, w: 0, ink: runInk }); run = "" }
                                    for (const cellOf of inked[r]) {
                                        const ch = cellOf.ch
                                        const c = ch.codePointAt(0)
                                        if (c < 0x250 || (c >= 0x2500 && c <= 0x259F)) {       // letters, and box drawing (the font's own)
                                            if (c >= 0x2500) { flush(); out.push({ r: r, c: col, t: ch, w: 1, ink: cellOf.ink }); col += 1; at = col; continue }
                                            if (run !== "" && cellOf.ink !== runInk) flush()
                                            if (run === "") { at = col; runInk = cellOf.ink }
                                            run += ch
                                            col += 1
                                            continue
                                        }
                                        flush()
                                        const w = wide(c) ? 2 : 1
                                        out.push({ r: r, c: col, t: ch, w: w, ink: cellOf.ink })
                                        col += w
                                        at = col
                                    }
                                    flush()
                                }
                                return out
                            }

                            Flickable {
                                id: textFlick
                                anchors.fill: parent
                                anchors.margins: 14
                                clip: true
                                contentWidth: Math.max(width, rawText.width * rawText.scale)
                                contentHeight: Math.max(height, rawText.height * rawText.scale)
                                boundsBehavior: Flickable.StopAtBounds

                                Item {
                                    id: rawText
                                    readonly property bool leftAligned: Admin.pane.align === "left"
                                    // a centred text (the fetch) is made smaller rather than cut at the pane's edge; a
                                    // left-aligned one (a long listing) keeps its size and scrolls
                                    transformOrigin: Item.TopLeft
                                    scale: leftAligned ? 1 : Math.min(1, (textFlick.width - 4) / Math.max(1, width), (textFlick.height - 4) / Math.max(1, height))
                                    x: leftAligned ? 6 : Math.max(0, (textFlick.width - width * scale) / 2)
                                    y: leftAligned ? 4 : Math.max(0, (textFlick.height - height * scale) / 2)
                                    width: Math.ceil(textPane.cols * textPane.cw) + 2
                                    height: textPane.lines.length * textPane.lh + 2
                                    Accessible.role: Accessible.StaticText
                                    Accessible.name: textPane.content
                                    Repeater {
                                        model: textPane.pieces
                                        Text {
                                            required property var modelData
                                            x: modelData.c * textPane.cw
                                            y: modelData.r * textPane.lh
                                            width: modelData.w > 0 ? modelData.w * textPane.cw : implicitWidth
                                            height: textPane.lh
                                            horizontalAlignment: modelData.w > 0 ? Text.AlignHCenter : Text.AlignLeft
                                            verticalAlignment: Text.AlignVCenter
                                            text: modelData.t
                                            color: modelData.ink !== "" ? modelData.ink : Theme.fg
                                            font.family: textPane.face
                                            font.pixelSize: textPane.fittedSize
                                            textFormat: Text.PlainText
                                            renderType: rawText.scale < 1 ? Text.QtRendering : Text.NativeRendering      // made smaller: letters stay whole
                                        }
                                    }
                                }
                            }
                        }

                        // actions
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: actionsCol.implicitHeight + 12
                            color: Theme.bgAlt
                            radius: 8
                            border.width: 0

                            ColumnLayout {
                                id: actionsCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 6
                                spacing: 6

                                // input prompt for actions that need a value
                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: Admin.prompt !== null
                                    spacing: 6
                                    Txt {
                                        text: Admin.prompt ? Admin.prompt.action.label.replace("…", "") + ":" : ""
                                        font.pixelSize: Theme.fontSmall
                                        font.bold: true
                                    }
                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: 26
                                        color: Theme.bgAlt
                                        border.width: 1
                                        border.color: Theme.line
                                        TextInput {
                                            id: promptInput
                                            anchors.fill: parent
                                            anchors.leftMargin: 8
                                            verticalAlignment: TextInput.AlignVCenter
                                            color: Theme.fg
                                            font.family: Theme.font
                                            font.pixelSize: Theme.fontSmall
                                            Keys.onPressed: ev => {
                                                if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) { Admin.submitPrompt(text); root.focusPanel(); ev.accepted = true }
                                                else if (ev.key === Qt.Key_Escape) { Admin.cancelPrompt(); root.focusPanel(); ev.accepted = true }
                                            }
                                            Txt {
                                                visible: parent.text === ""
                                                text: Admin.prompt ? Admin.prompt.action.input : ""
                                                color: Theme.fgFaint
                                                height: parent.height
                                                font.pixelSize: Theme.fontSmall
                                            }
                                        }
                                        Connections {
                                            target: Admin
                                            function onPromptChanged() {
                                                if (Admin.prompt) { promptInput.text = ""; promptInput.forceActiveFocus() }
                                            }
                                        }
                                    }
                                    Btn { label: "RUN"; onClicked: { Admin.submitPrompt(promptInput.text); root.focusPanel() } }
                                    Btn { label: "CANCEL"; onClicked: { Admin.cancelPrompt(); root.focusPanel() } }
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    visible: Admin.rowActions.length > 0 && Admin.prompt === null
                                    spacing: 6
                                    Txt {
                                        text: "SELECTED: " + (Admin.selected ? Admin.selected.cells[Admin.pane.nameCol || 0] : "—")
                                        color: Theme.fgDim
                                        font.pixelSize: Theme.fontSmall
                                        height: 24
                                        width: 280
                                        elide: Text.ElideRight
                                    }
                                    Repeater {
                                        id: rowRepeater
                                        model: Admin.rowActions
                                        Btn {
                                            id: rowBtn
                                            required property var modelData
                                            required property int index
                                            label: (index < 12 ? "F" + (index + 1) + " " : "") + modelData.label + (modelData.terminal ? " ↗" : "")
                                            confirm: !!modelData.confirm
                                            danger: !!modelData.danger
                                            enabled: Admin.selected !== null
                                            // "CONFIRM?" is asked about one row: with another selected by the time of the
                                            // answer (the arrows, a refresh) it is asked again
                                            property string askedOf: ""
                                            onArmedChanged: if (armed) askedOf = Admin.selectedId
                                            Connections {
                                                target: Admin
                                                function onSelectedIdChanged() { Qt.callLater(rowBtn.recheck) }
                                            }
                                            function recheck() { if (armed && askedOf !== Admin.selectedId) armed = false }
                                            onClicked: if (!confirm || askedOf === Admin.selectedId) Admin.trigger(modelData, true)
                                        }
                                    }
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    visible: Admin.globalActions.length > 0 && Admin.prompt === null
                                    spacing: 6
                                    Txt { text: "GLOBAL:"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; height: 24; width: 70 }
                                    Repeater {
                                        id: globalRepeater
                                        model: Admin.globalActions
                                        Btn {
                                            required property var modelData
                                            required property int index
                                            label: (index < 9 ? "Alt+" + (index + 1) + " " : "") + modelData.label + (modelData.terminal ? " ↗" : "")
                                            confirm: !!modelData.confirm
                                            danger: !!modelData.danger
                                            active: modelData.active ? modelData.active() : false
                                            onClicked: Admin.trigger(modelData, false)
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Splitter {
                        x: body.catWidth + body.sash + body.centerWidth
                        width: body.sash
                        height: body.height
                        vertical: true
                        property real start: 0
                        onStarted: { start = body.rightWidth; root.dragStart() }
                        onDragged: d => root.rightFrac = root.rightFit((start - d) / Math.max(1, body.avail))
                        onFinished: root.dragEnd()
                        onReset: root.resetLayout(["rightFrac"])
                    }

                    // shells: LOG (GUI actions) / SHELL (yours) behind tabs
                    ColumnLayout {
                        id: shells
                        x: body.catWidth + 2 * body.sash + body.centerWidth
                        width: body.rightWidth
                        height: body.height
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            visible: AdminTerm.available
                            spacing: 4
                            Btn {
                                label: "LOG  Alt+L"
                                active: AdminTerm.session === "log" && embeddedTerminal.terminalFocused
                                rounded: true
                                quiet: !active
                                onClicked: root.showShell("log")
                            }
                            Btn {
                                label: "SHELL  Alt+S"
                                active: AdminTerm.session === "user" && embeddedTerminal.terminalFocused
                                rounded: true
                                quiet: !active
                                onClicked: root.showShell("user")
                            }
                            Txt {
                                Layout.fillWidth: true
                                Layout.leftMargin: 6
                                elide: Text.ElideRight
                                font.pixelSize: Theme.fontSmall
                                color: Theme.fgFaint
                                text: AdminTerm.session === "log"
                                    ? "native PTY · gui actions · " + AdminTerm.userShellName + " · sudo asks here"
                                    : "native PTY · " + AdminTerm.userShellName + " · yours"
                            }
                            Btn { label: "^C"; flat: true; fontSize: 10; onClicked: AdminTerm.interrupt() }
                            Btn { label: "CLEAR  ^L"; flat: true; fontSize: 10; onClicked: AdminTerm.clear() }
                        }

                        // Loaded, not declared: its QMLTermWidget module comes from the optional qmltermwidget package, and a
                        // missing import in a declared type would stop the whole shell from loading. Without it the loader
                        // stays empty and the plain Terminal below takes over.
                        Loader {
                            id: embeddedTerminal
                            readonly property bool terminalFocused: item ? item.terminalFocused : false
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: AdminTerm.available
                            active: Config.adminEmbeddedTerminal
                            source: "EmbeddedTerminal.qml"
                        }

                        // Fallback when the native embedded terminal is disabled in TUNER.
                        Terminal {
                            id: terminal
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: !AdminTerm.available
                            Keys.onEscapePressed: root.focusPanel()
                        }
                    }
                }

                // ---------------------------------------------------- legend (YaST)
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 24
                    color: Theme.bgRaised
                    radius: 7
                    Txt {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        text: "Alt+P PANEL/SHELL   1–9 section   Tab/Shift+Tab subsection   ↑↓ select   F1–F12 action   Alt+1–9 global   Alt+L log   Alt+S shell   ^R refresh   ESC close"
                        color: Theme.fgDim
                        font.pixelSize: Theme.fontSmall
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
