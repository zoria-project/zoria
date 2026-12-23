// PanelPopups.qml — the bar's own popups for a panel of your own or the dock, hung from its blocks (host.cells). Each is made
// only while the panel holds the block it hangs from.
import QtQuick
import Quickshell

Item {
    id: root
    required property var host                   // the window they hang from
    required property string from                // its id: Ui.popupFrom while one of them is open
    property var names: []                       // the blocks it holds
    function has(kind) { return Array.isArray(names) && names.indexOf(kind) >= 0 }
    LazyLoader { id: calendarPop; active: root.has("clock"); CalendarPopup { barWindow: root.host; from: root.from; anchorItem: root.host.cells.clock || null } }
    LazyLoader { id: audioPop; active: root.has("vol"); AudioPopup { barWindow: root.host; from: root.from; anchorItem: root.host.cells.vol || null } }
    LazyLoader { id: netPop; active: root.has("net"); NetPopup { barWindow: root.host; from: root.from; anchorItem: root.host.cells.net || null } }
    LazyLoader { id: batteryPop; active: root.has("bat"); BatteryPopup { barWindow: root.host; from: root.from; anchorItem: root.host.cells.bat || null } }
    function shown() {
        for (const l of [calendarPop, audioPop, netPop, batteryPop]) if (l.item && l.item.visible) return l.item.name
        return ""
    }
}
