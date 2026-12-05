// ChangesPage.qml — the MY CHANGES page (PRESETS 0.15): every knob whose value differs from the applied preset, each with a reset
// button, and below them the knobs no preset sets that differ from the shipped default. Buttons: reset all, save as my preset,
// export and import (one JSON file). Reset to the preset never touches a knob that still equals it.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components
import "settingsPages.js" as Pages

Column {
    id: root
    spacing: 10
    readonly property var list: Settings.overrides()
    // knobs that are not part of any preset (compositor gaps, the screensaver, ...) and were changed
    readonly property var own: { Settings.values; return Settings.schema.filter(i => i.noPreset && !i.editorOnly && Settings.shown(i) && Settings.changed(i)) }
    property string presetName: ""
    function shown(v) { return Array.isArray(v) ? v.join(", ") : String(v) }

    component ChangeRow: Item {
        id: change
        property var item: ({})
        property string now: ""
        property string base: ""
        property int index: 0
        signal reset()
        width: parent ? parent.width : 0
        implicitHeight: 46
        Rectangle { visible: change.index > 0; x: 14; width: parent.width - 28; height: 1; color: Theme.lineDim }
        RowLayout {
            x: 14
            width: parent.width - 28
            height: parent.height
            spacing: 12
            Column {
                Layout.fillWidth: true
                Layout.preferredWidth: 100
                spacing: 1
                Txt { width: parent.width; text: Pages.describe(change.item).title; font.pixelSize: Theme.fontNormal; elide: Text.ElideRight }
                Txt { width: parent.width; text: Pages.title(change.item.group); color: Theme.fgDim; font.pixelSize: Math.max(9, Theme.fontSmall - 1); elide: Text.ElideRight }
            }
            Txt {
                Layout.preferredWidth: 220
                horizontalAlignment: Text.AlignRight
                text: change.now + "   (was " + change.base + ")"
                color: Theme.fgDim
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideMiddle
            }
            Btn { label: "Reset"; onClicked: change.reset() }
        }
    }

    Txt {
        width: parent.width
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
        color: Theme.fgDim
        text: Config.presetName === "" ? "No preset has been applied yet, so there is nothing to compare with. Apply one under Presets."
            : root.list.length === 0 ? "Nothing differs from " + Config.presetName + "."
            : root.list.length + (root.list.length === 1 ? " setting differs from " : " settings differ from ") + Config.presetName + "."
    }
    Rectangle {
        visible: root.list.length > 0
        width: root.width
        implicitHeight: overrides.implicitHeight
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim
        Column {
            id: overrides
            width: parent.width
            Repeater {
                model: root.list
                ChangeRow {
                    required property var modelData
                    required property int index
                    item: modelData.item
                    now: root.shown(modelData.now)
                    base: root.shown(modelData.base)
                    index: index
                    onReset: Settings.resetOverride(modelData)
                }
            }
        }
    }
    Row {
        spacing: 6
        Btn { label: "Reset all to " + (Config.presetName || "the preset"); enabled: root.list.length > 0; onClicked: Settings.resetAllOverrides() }
        Btn { label: "Export"; onClicked: Settings.exportChanges() }
        Btn { label: "Import"; onClicked: Settings.importChanges() }
    }

    Txt {
        visible: root.own.length > 0
        text: "Not part of any preset"
        color: Theme.fgDim
        font.pixelSize: Theme.fontSmall
        font.bold: true
        topPadding: 6
    }
    Rectangle {
        visible: root.own.length > 0
        width: root.width
        implicitHeight: ownRows.implicitHeight
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim
        Column {
            id: ownRows
            width: parent.width
            Repeater {
                model: root.own
                ChangeRow {
                    required property var modelData
                    required property int index
                    item: modelData
                    now: root.shown(Settings.get(modelData))
                    base: root.shown(Settings.defaults[Settings.id(modelData)])
                    index: index
                    onReset: Settings.reset(modelData)
                }
            }
        }
    }

    Txt {
        text: "Keep this look"
        color: Theme.fgDim
        font.pixelSize: Theme.fontSmall
        font.bold: true
        topPadding: 6
    }
    Rectangle {
        width: root.width
        implicitHeight: keep.implicitHeight + 20
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim
        RowLayout {
            id: keep
            x: 14
            y: 10
            width: parent.width - 28
            spacing: 8
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 28
                radius: Math.min(Theme.radius, 4)
                color: Theme.bg
                border.width: 1
                border.color: nameInput.activeFocus ? Theme.accent : Theme.lineDim
                TextInput {
                    id: nameInput
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                    clip: true
                    selectByMouse: true
                    text: root.presetName
                    onTextChanged: root.presetName = text
                    Txt { visible: !parent.text.length; text: "Name for my preset"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Btn { label: "Save as my preset"; enabled: root.presetName.trim() !== ""; onClicked: Settings.saveCustomPreset(root.presetName) }
        }
    }
    Txt { width: parent.width; wrapMode: Text.Wrap; font.pixelSize: Math.max(9, Theme.fontSmall - 1); color: Theme.fgFaint; visible: text !== ""; text: Settings.changesStatus || Settings.presetStatus }
}
