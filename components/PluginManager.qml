import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services

Column {
    id: root
    spacing: 10
    Txt {
        width: parent.width
        text: "Plugins run with your session’s access. Enable only packages you trust."
        wrapMode: Text.WordWrap
        color: Theme.fgDim
    }
    RowLayout {
        width: parent.width
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 36
            color: Theme.bgRaised
            radius: 5
            TextInput {
                id: location
                anchors.fill: parent
                anchors.margins: 8
                color: Theme.fg
                font.family: Theme.font
                clip: true
                selectByMouse: true
                Text { anchors.fill: parent; visible: !location.text && !location.activeFocus; text: "Plugin folder path"; color: Theme.fgDim; font.family: Theme.font }
            }
        }
        Btn { label: "Install folder"; onClicked: Plugins.install(location.text) }
        Btn { label: "Refresh"; onClicked: Plugins.refresh() }
    }
    Txt { width: parent.width; text: Plugins.status; visible: text !== ""; wrapMode: Text.WordWrap }
    Txt { text: "No plugins installed"; visible: Plugins.available.length === 0; color: Theme.fgDim }
    Repeater {
        model: Plugins.available
        Rectangle {
            id: card
            required property var modelData
            width: root.width
            implicitHeight: contents.implicitHeight + 20
            color: Theme.bgAlt
            radius: 6
            Column {
                id: contents
                x: 10; y: 10; width: parent.width - 20
                spacing: 6
                RowLayout {
                    width: parent.width
                    Txt { Layout.fillWidth: true; text: card.modelData.name; font.bold: true }
                    Btn {
                        label: Plugins.enabled(card.modelData.id) ? "Disable" : "Enable"
                        enabled: card.modelData.valid || Plugins.enabled(card.modelData.id)
                        onClicked: Plugins.toggle(card.modelData.id)
                    }
                    Btn { label: "Remove"; confirm: true; onClicked: Plugins.remove(card.modelData.id) }
                }
                Txt { width: parent.width; text: card.modelData.description || ""; wrapMode: Text.WordWrap }
                Txt {
                    width: parent.width
                    visible: card.modelData.valid
                    text: (card.modelData.author || "") + " · " + (card.modelData.version || "") + " · " + (card.modelData.license || "")
                    color: Theme.fgDim; wrapMode: Text.WordWrap
                }
                Txt {
                    width: parent.width
                    text: card.modelData.error || Plugins.errors[card.modelData.id] || ""
                    visible: text !== ""
                    color: Theme.critical; wrapMode: Text.WordWrap
                }
            }
        }
    }
}
