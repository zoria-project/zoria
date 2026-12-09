// CellBar.qml — the bars of the text-mode presets, one row of whole character cells.
//   oia      IBM 3270 (PRESETS 4.8): the operator information row. System state at the left, the session letters,
//            then the live fields: CPU, MEM, network, volume, battery, keyboard, clock.
//   menubar  MS-DOS (PRESETS 5.8): a grey menu row with red hotkey letters at the left, text modules at the right.
// Nothing here is drawn smoothly: every field is a CellText whose width is a count of cells.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

Item {
    id: root
    required property var bar
    property alias panelsItem: panelsItem
    readonly property Item clockItem: oia ? oiaClock : dosClock
    readonly property bool oia: Config.barStyle === "oia"
    property date now: new Date()
    Timer { interval: 1000; running: true; repeat: true; triggeredOnStart: true; onTriggered: root.now = new Date() }

    function pad3(v) { return String(Math.max(0, Math.min(999, Math.round(v)))).padStart(3, "0") }
    readonly property bool busy: SysMon.cpu > 0.9 || Jobs.jobs.some(j => j.running)
    readonly property string letters: "ABCDEFGHIJKL"

    Rectangle { anchors.fill: parent; color: Theme.panel }
    // The 3270 PF-key row takes the upper row of a two-row bar; the OIA sits on the lower one.
    readonly property int oiaY: oia && Config.pfRowShow && height >= 2 * Cell.h ? height - Cell.h : 0
    PfRow { visible: root.oia && Config.pfRowShow && root.height >= 2 * Cell.h; x: 0; y: 0; width: parent.width }

    // ---------------------------------------------------------------- IBM 3270: the operator information row
    Row {
        id: oiaLeft
        visible: root.oia
        x: Cell.w; y: root.oiaY; height: Cell.h
        spacing: 0
        CellText { text: root.busy ? "X SYSTEM" : "READY"; reverse: root.busy; color: Theme.panelInk; reverseGround: Theme.panelInk; reverseInk: Theme.panel }
        CellText { text: "  " }
        Repeater {
            model: Math.min(KWin.count, root.letters.length)
            Item {
                id: slot
                required property int index
                width: 3 * Cell.w; height: Cell.h
                CellText { text: " " + root.letters.charAt(slot.index) + " "; reverse: slot.index + 1 === KWin.current
                    color: Theme.fgDim; reverseGround: Theme.panelInk; reverseInk: Theme.panel }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: KWin.switchTo(slot.index + 1) }
            }
        }
    }
    Row {
        id: oiaRight
        visible: root.oia
        height: Cell.h; y: root.oiaY
        x: Math.max(oiaLeft.x + oiaLeft.width + Cell.w, Cell.downW(parent.width - width - Cell.w))
        spacing: 0
        CellText { visible: Config.barHas("cpu"); text: "CPU " + root.pad3(SysMon.cpu * 100) + "%  "; color: Theme.panelInk }
        CellText { visible: Config.barHas("mem"); text: "MEM " + root.pad3(SysMon.mem * 100) + "%  "; color: Theme.panelInk }
        CellText { visible: Config.barHas("net"); text: (Net.online ? (Net.type === "ethernet" ? "ETH" : "WIFI") : "NET DOWN") + "  "; color: Net.online ? Theme.panelInk : Theme.critical }
        CellText { visible: Config.barHas("vol"); text: "VOL " + (Audio.muted ? "MUT" : root.pad3(Audio.volume * 100)) + "  "; color: Theme.panelInk }
        CellText { visible: Config.barHas("bat") && SysMon.batPct >= 0; text: "BAT " + root.pad3(SysMon.batPct) + "%  "; color: SysMon.batPct <= 15 ? Theme.critical : Theme.panelInk }
        CellText { visible: Config.barHas("kbd") && Kbd.current !== ""; text: String(Kbd.current).toUpperCase().slice(0, 4).padEnd(4, " ") + "  "; color: Theme.panelInk }
        CellText { id: oiaClock; visible: Config.barHas("clock"); text: Qt.formatDateTime(root.now, Config.clockFormat); color: Theme.high
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.bar.pop("calendar") } }
    }

    // ---------------------------------------------------------------- MS-DOS: the menu bar
    Row {
        id: menus
        visible: !root.oia
        x: Cell.w; y: 0; height: Cell.h
        spacing: 0
        component MenuItem: Item {
            id: mi
            property string label: ""            // the hotkey letter is the first one
            property bool hot: false
            property bool open: false
            signal activated()
            width: (label.length + 2) * Cell.w; height: Cell.h
            CellText {
                x: 0
                text: " " + (Config.hotkeyHighlight && !mi.open ? "<font color='" + Theme.hotkey + "'>" + mi.label.charAt(0) + "</font>" : mi.label.charAt(0))
                    + mi.label.slice(1) + " "
                textFormat: Text.StyledText
                width: parent.width
                color: Theme.panelInk
                reverse: mi.open || mouse.containsMouse
            }
            MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: mi.activated() }
        }
        MenuItem { label: "≡ Menu"; open: Ui.launcher; onActivated: { root.bar.target(); Ui.toggleLauncher() } }
        MenuItem { id: panelsItem; label: "Panels"; open: Ui.popup === "panels" && root.bar.here; onActivated: root.bar.pop("panels") }
        MenuItem { label: "System"; open: Ui.sidebar; onActivated: { root.bar.target(); Ui.toggleSidebar() } }
        MenuItem { label: "Help"; open: Ui.help; onActivated: Ui.toggleHelp() }
    }
    Row {
        id: dosRight
        visible: !root.oia
        height: Cell.h; y: 0
        x: Math.max(menus.x + menus.width + Cell.w, Cell.downW(parent.width - width - Cell.w))
        spacing: 0
        Repeater {
            model: Config.barHas("workspaces") ? Math.min(KWin.count, 9) : 0
            Item {
                id: ws
                required property int index
                width: 2 * Cell.w; height: Cell.h
                CellText { text: " " + (ws.index + 1); reverse: ws.index + 1 === KWin.current; color: Theme.panelInk
                    reverseGround: Theme.panelInk; reverseInk: Theme.panel }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: KWin.switchTo(ws.index + 1) }
            }
        }
        CellText { text: "  " }
        CellText { visible: Config.barHas("cpu"); text: "CPU " + Math.round(SysMon.cpu * 100) + "%  "; color: Theme.panelInk }
        CellText { visible: Config.barHas("mem"); text: "MEM " + Math.round(SysMon.mem * 100) + "%  "; color: Theme.panelInk }
        CellText { id: dosClock; visible: Config.barHas("clock"); text: Qt.formatDateTime(root.now, Config.clockFormat); color: Theme.panelInk
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.bar.pop("calendar") } }
    }
}
