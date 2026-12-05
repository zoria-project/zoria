// PartsPage.qml — the PARTS page of the settings (PRESETS 0.15). A preset is eight slots; here each slot can take its values from
// any preset, one at a time. A slot that equals a preset says so; one that equals none says "custom". Applying a whole preset
// (PRESETS) puts every slot back on it. Nothing is hidden: every slot lists every preset, one slot's list open at a time.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 10

    readonly property string current: Config.presetName
    readonly property var custom: Settings.slots.filter(s => { const src = Settings.slotSource(s.id); return src !== "" && src !== root.current })
    property string open: ""                       // the slot whose list of presets is showing

    Txt {
        width: parent.width
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
        color: Theme.fgDim
        text: (root.current !== "" ? "Preset: " + root.current + ". " : "No preset applied yet. ")
            + (root.custom.length > 0 ? "Parts from elsewhere: " + root.custom.map(s => s.label).join(", ") + "." : "Every part follows the preset.")
    }

    Rectangle {
        width: root.width
        implicitHeight: slotRows.implicitHeight
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim

        Column {
            id: slotRows
            width: parent.width
            Repeater {
                model: Settings.slots
                Item {
                    id: card
                    required property var modelData
                    required property int index
                    readonly property string source: Settings.slotSource(modelData.id)
                    readonly property bool expanded: root.open === modelData.id
                    width: slotRows.width
                    implicitHeight: head.height + (choices.visible ? choices.implicitHeight + 12 : 0)

                    Rectangle { visible: card.index > 0; x: 14; width: parent.width - 28; height: 1; color: Theme.lineDim }
                    Rectangle {                    // differs from the preset: the same mark as a changed setting
                        visible: card.source !== "" && card.source !== root.current
                        x: 3
                        y: 10
                        width: 3
                        height: head.height - 20
                        radius: Theme.radius > 0 ? 1.5 : 0
                        color: card.source === "custom" ? Theme.amber : Theme.accent
                    }
                    RowLayout {
                        id: head
                        x: 14
                        width: parent.width - 28
                        height: 50
                        spacing: 12
                        Column {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 100
                            spacing: 2
                            Txt { width: parent.width; text: card.modelData.label; font.pixelSize: Theme.fontNormal; elide: Text.ElideRight }
                            Txt {
                                width: parent.width
                                text: card.modelData.help.charAt(0).toUpperCase() + card.modelData.help.slice(1)
                                color: Theme.fgDim
                                font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                                elide: Text.ElideRight
                            }
                        }
                        SettingCombo {
                            Layout.preferredWidth: 220
                            text: card.source === "custom" ? "Custom" : card.source === "" || card.source === root.current ? "Follows the preset"
                                : "From " + card.source
                            textColor: card.source === "custom" ? Theme.amber : Theme.fg
                            open: card.expanded
                            onToggled: root.open = card.expanded ? "" : card.modelData.id
                        }
                    }
                    Flow {
                        id: choices
                        visible: card.expanded
                        anchors.top: head.bottom
                        x: 14
                        width: parent.width - 28
                        spacing: 4
                        Btn {
                            label: "The preset" + (root.current !== "" ? " (" + root.current + ")" : "")
                            enabled: root.current !== ""
                            active: card.source === root.current
                            onClicked: { Settings.applySlot(card.modelData.id, root.current); root.open = "" }
                        }
                        Repeater {
                            model: card.expanded ? Settings.builtinPresets.filter(p => p.name !== root.current) : []
                            Btn {
                                required property var modelData
                                label: modelData.name
                                active: card.source === modelData.name
                                onClicked: { Settings.applySlot(card.modelData.id, modelData.name); root.open = "" }
                            }
                        }
                    }
                }
            }
        }
    }
    Txt {
        width: parent.width
        wrapMode: Text.Wrap; font.pixelSize: Math.max(9, Theme.fontSmall - 1); color: Theme.fgFaint
        text: Settings.presetStatus
        visible: text !== ""
    }
}
