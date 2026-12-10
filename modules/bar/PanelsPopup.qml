// PanelsPopup.qml — open/close the floating panels (modules/panels).
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

BarPopup {
    id: root
    name: "panels"
    title: "PANELS"
    popupWidth: 300

    Repeater {
        model: Panels.list
        ListRow {
            required property var modelData
            glyph: Theme.g(modelData.glyph)
            text: modelData.label
            aside: modelData.hint
            current: !modelData.external && Panels.isOpen(modelData.key)
            trailing: modelData.external ? "↗" : Panels.isOpen(modelData.key) ? "OPEN" : Panels.background[modelData.key] ? "TRAY" : ""
            onClicked: { Ui.targetScreen = root.barWindow.screen; Panels.toggle(modelData.key) }
        }
    }
    Row {
        spacing: 6
        Btn { label: "CLOSE ALL"; onClicked: { for (const p of Panels.all) if (!p.external) { Panels.setOpen(p.key, false); Panels.hostQuit(p.key) } } }
    }
}
