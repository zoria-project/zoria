// Desktop menu composition.
import QtQuick
import QtQuick.Layouts
import qs.components
import qs.config
import qs.services

Column {
    id: editor
    objectName: "desktopMenuEditor"
    property bool expanded: false
    readonly property var order: Menus.desktopOrder
    readonly property var available: Menus.desktopChoices.filter(c => !order.includes(c.key))
    spacing: 4
    bottomPadding: 6

    function commit(keys) { Settings.setConfig("desktopMenuItems", keys) }
    function toggle(key) {
        commit(order.includes(key) ? order.filter(k => k !== key) : order.concat([key]))
    }
    function move(key, delta) {
        const keys = order.slice()
        const from = keys.indexOf(key), to = from + delta
        if (from < 0 || to < 0 || to >= keys.length) return
        keys.splice(from, 1)
        keys.splice(to, 0, key)
        commit(keys)
    }
    RowLayout {
        x: 12
        width: parent.width - 24
        height: Math.max(42, implicitHeight)
        Txt { Layout.fillWidth: true; text: "Desktop right-click menu"; wrapMode: Text.Wrap }
        Btn { label: editor.expanded ? "DONE" : "EDIT"; onClicked: editor.expanded = !editor.expanded }
        Btn {
            label: "RESET"
            flat: true
            onClicked: Settings.reset(Settings.schema.find(i => i.key === "desktopMenuItems"))
        }
    }
    Repeater {
        model: editor.expanded ? editor.order.concat(editor.available.map(c => c.key)) : []
        RowLayout {
            id: row
            required property string modelData
            required property int index
            readonly property bool onMenu: index < editor.order.length
            readonly property string title: Menus.desktopChoices.find(c => c.key === modelData)?.label ?? modelData
            readonly property bool off: modelData.startsWith("panel:") && Panels.off(modelData.slice(6))
            x: 12
            width: editor.width - 24
            height: Math.max(30, implicitHeight)
            Txt {
                Layout.fillWidth: true
                text: row.title + (row.off ? " (panel disabled)" : "")
                wrapMode: Text.Wrap
                color: row.onMenu ? Theme.fg : Theme.fgDim
            }
            Btn {
                visible: row.onMenu
                enabled: row.index > 0
                label: "↑"
                Accessible.name: "Move up " + row.title
                onClicked: editor.move(row.modelData, -1)
            }
            Btn {
                visible: row.onMenu
                enabled: row.index < editor.order.length - 1
                label: "↓"
                Accessible.name: "Move down " + row.title
                onClicked: editor.move(row.modelData, 1)
            }
            SettingSwitch {
                checked: row.onMenu
                enabled: !row.off || row.onMenu
                Accessible.name: row.title
                onToggled: editor.toggle(row.modelData)
            }
        }
    }
}
