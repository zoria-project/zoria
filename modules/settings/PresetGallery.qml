// PresetGallery.qml — the Presets page outside the CIRRUS Control Panel: the families (PRESETS D26; seven since D38), each a card with a
// small picture of its desktop (its own colours, corners, bar edge and dock) and its variants as a row of choices under
// it. A choice shows that variant in the card's picture and in the bar above; Apply (or a double click) applies it, Undo
// goes back to what was there before. Your own presets sit below as choices of their own, with save and delete.
// Six cards instead of eighteen: the page is read at a glance and built in a fraction of the time.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import "settingsPages.js" as Pages

Column {
    id: root
    spacing: 12

    property int picked: -1                        // -1: the applied preset
    property bool mine: true                       // the "Your presets" part (the first-run welcome leaves it out)
    property string customName: ""
    property bool showVariants: false              // the heads up front; their variants behind one switch (PRESETS D28)
    readonly property int variantCount: Settings.families.reduce((n, f) => n + f.members.length - 1, 0)
    readonly property int appliedIndex: Settings.presets.findIndex(p => p.name === Config.presetName)
    readonly property int chosenIndex: picked >= 0 ? picked : Math.max(0, appliedIndex)
    readonly property var chosen: Settings.presets[chosenIndex] || null
    readonly property int columns: width >= 840 ? 3 : 2
    readonly property int gap: 12
    function v(preset, key, fallback) {
        const values = preset && preset.values ? preset.values : {}
        // a preset that names no surface or panel wears its own ground there (Theme.qml), never the running preset's
        const own = key === "theme.surface" || key === "theme.panel" ? values["theme.bg"] : undefined
        const x = values[key] !== undefined ? values[key] : own !== undefined ? own : Settings.defaults[key]
        return x === undefined || x === "" ? fallback : x
    }
    function indexOf(name) { return Settings.presets.findIndex(p => p.name === name) }
    function pick(name) { root.picked = indexOf(name) }
    function applyNamed(name) { const i = indexOf(name); if (i >= 0) { root.picked = i; Settings.applyPreset(Settings.presets[i]) } }

    // a small picture of a preset's desktop: its root, bar, a window and the dock, in its own colours and corners
    component Preview: Rectangle {
        id: pv
        property var preset: null
        readonly property real r: Math.min(8, Number(root.v(preset, "theme.radius", 0)) / 2)
        readonly property bool barOnTop: root.v(preset, "config.barPosition", "top") === "top"
        readonly property bool dock: String(root.v(preset, "config.desktopLayout", "")).indexOf("dock") >= 0
        readonly property color paper: root.v(preset, "theme.bg", "#202020")
        color: {
            const d = String(root.v(preset, "theme.desktop", ""))
            return d === "" || d === "transparent" || d === "#00000000" ? paper : d
        }
        radius: Math.min(Theme.radius, 6)
        clip: true
        Image {                                    // the preset's own desktop picture (D28), small: a card is all it fills
            anchors.fill: parent
            readonly property string wall: String(root.v(pv.preset, "config.presetWallpaper", ""))
            // only what the preset itself says: a window of its own may have started in another preset's look
            readonly property string scene: String((pv.preset && pv.preset.values && pv.preset.values["config.presetScene"]) || "")
            source: scene !== "" ? "file://" + Quickshell.shellPath("vendor/scrim/scenes/" + scene + "/still.png")
                : wall !== "" ? "file://" + Quickshell.shellPath("assets/wallpapers/" + wall) : ""
            sourceSize.width: 480
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
        }
        Rectangle {                                // the bar
            width: parent.width
            height: Math.max(8, parent.height * 0.07)
            y: pv.barOnTop ? 0 : parent.height - height
            color: root.v(pv.preset, "theme.panel", pv.paper)
            Rectangle {
                x: 5; anchors.verticalCenter: parent.verticalCenter
                width: 14; height: Math.max(4, parent.height * 0.5)
                radius: pv.r > 0 ? 2 : 0
                color: root.v(pv.preset, "theme.accent", "#3d8fe0")
            }
            Rectangle {
                anchors.right: parent.right; anchors.rightMargin: 5; anchors.verticalCenter: parent.verticalCenter
                width: 20; height: 2
                color: root.v(pv.preset, "theme.fgDim", "#a0a0a0")
            }
        }
        Rectangle {                                // a window
            x: parent.width * 0.15
            y: parent.height * 0.2
            width: parent.width * 0.58
            height: parent.height * 0.56
            radius: pv.r
            color: root.v(pv.preset, "theme.surface", root.v(pv.preset, "theme.bgAlt", pv.paper))
            border.width: 1
            border.color: root.v(pv.preset, "theme.line", "#404040")
            Column {
                x: 7; y: 7; spacing: 4
                Rectangle { width: 40; height: 3; color: root.v(pv.preset, "theme.fg", "#e0e0e0") }
                Rectangle { width: 56; height: 2; color: root.v(pv.preset, "theme.fgDim", "#a0a0a0") }
                Rectangle { width: 46; height: 2; color: root.v(pv.preset, "theme.fgDim", "#a0a0a0") }
            }
            Rectangle {
                anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 6
                width: 20; height: 7
                radius: pv.r > 0 ? 2 : 0
                color: root.v(pv.preset, "theme.accent", "#3d8fe0")
            }
        }
        Rectangle {                                // the dock
            visible: pv.dock
            anchors.horizontalCenter: parent.horizontalCenter
            y: pv.barOnTop ? parent.height - height - 5 : parent.height - height - 14
            width: parent.width * 0.36
            height: Math.max(7, parent.height * 0.07)
            radius: pv.r > 0 ? 3 : 0
            color: root.v(pv.preset, "theme.panel", pv.paper)
            border.width: 1
            border.color: root.v(pv.preset, "theme.lineDim", "#303030")
        }
    }

    // one choice: a preset's name as a pill; the chosen one in the accent's container, the applied one ticked
    component Choice: Rectangle {
        id: ch
        property string name: ""
        readonly property int index: root.indexOf(name)
        readonly property bool isChosen: index === root.chosenIndex
        readonly property bool isApplied: index === root.appliedIndex
        implicitWidth: chText.implicitWidth + 20
        implicitHeight: 26
        radius: height / 2
        color: isChosen ? Theme.accentSoft : chMouse.containsMouse ? Theme.alpha(Theme.fg, 0.1) : Theme.alpha(Theme.fg, 0.05)
        border.width: isChosen ? 1 : 0
        border.color: Theme.alpha(Theme.accent, 0.5)
        Txt {
            id: chText
            anchors.centerIn: parent
            text: (ch.isApplied ? "✓ " : "") + ch.name
            color: ch.isChosen ? Theme.accentInk : Theme.fg
            font.pixelSize: Theme.fontSmall
            font.bold: ch.isChosen
        }
        MouseArea {
            id: chMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.picked = ch.index
            onDoubleClicked: root.applyNamed(ch.name)
        }
        Accessible.role: Accessible.RadioButton
        Accessible.name: name
        Accessible.checked: isChosen
    }

    // ---- the chosen preset and what to do with it
    Rectangle {
        width: root.width
        implicitHeight: detail.implicitHeight + 24
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim
        RowLayout {
            id: detail
            x: 14
            y: 12
            width: parent.width - 28
            spacing: 12
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3
                RowLayout {
                    spacing: 8
                    Txt {
                        text: root.chosen ? root.chosen.name : ""
                        font.family: Theme.fontDisplay
                        font.pixelSize: Theme.fontLarge + 2
                        font.bold: true
                    }
                    Txt {
                        visible: !!root.chosen && !!root.chosen.variantOf
                        text: root.chosen && root.chosen.variantOf ? "a variant of " + root.chosen.variantOf : ""
                        color: Theme.fgDim
                        font.pixelSize: Theme.fontSmall
                    }
                    Txt {
                        visible: root.chosenIndex === root.appliedIndex
                        text: "Applied"
                        color: Theme.accentInk
                        font.pixelSize: Theme.fontSmall
                    }
                }
                Txt {
                    Layout.fillWidth: true
                    text: root.chosen ? Pages.sentence(root.chosen.about) : ""
                    color: Theme.fgDim
                    font.pixelSize: Theme.fontSmall
                    wrapMode: Text.Wrap
                }
            }
            Btn {
                label: "Undo"
                enabled: Settings.canRevertPreset
                onClicked: Settings.revertPreset()
            }
            Btn {
                label: "Apply"
                active: true
                enabled: root.chosen !== null && root.chosenIndex !== root.appliedIndex
                onClicked: if (root.chosen) Settings.applyPreset(root.chosen)
            }
        }
    }
    Txt {
        width: root.width
        visible: Settings.presetStatus !== ""
        text: Settings.presetStatus
        color: Theme.fgDim
        font.pixelSize: Theme.fontSmall
    }

    // ---- the families
    Flow {
        width: root.width
        spacing: root.gap
        Repeater {
            model: Settings.families
            Rectangle {
                id: card
                required property var modelData
                readonly property var members: modelData.members
                // the card shows the chosen preset when it is one of its own, else the applied one, else the head
                readonly property var shown: {
                    const names = members.map(m => m.name)
                    if (root.chosen && names.indexOf(root.chosen.name) >= 0) return root.chosen
                    const applied = Settings.presets[root.appliedIndex]
                    if (applied && names.indexOf(applied.name) >= 0) return applied
                    return modelData.head
                }
                readonly property bool holdsChosen: root.chosen !== null && members.some(m => m.name === root.chosen.name)
                readonly property bool holdsApplied: members.some(m => m.name === Config.presetName)
                width: (root.width - (root.columns - 1) * root.gap) / root.columns
                implicitHeight: body.implicitHeight + 24
                radius: Theme.radius
                color: cardMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                border.width: holdsChosen ? 2 : 1
                border.color: holdsChosen ? Theme.accent : Theme.lineDim

                Column {
                    id: body
                    x: 12
                    y: 12
                    width: parent.width - 24
                    spacing: 9
                    RowLayout {
                        width: parent.width
                        spacing: 6
                        Txt {
                            text: card.modelData.group.toUpperCase()
                            color: Theme.fgFaint
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 1
                        }
                        Item { Layout.fillWidth: true }
                        Txt {
                            visible: card.holdsApplied
                            text: "in use"
                            color: Theme.accentInk
                            font.pixelSize: 10
                        }
                    }
                    Item {
                        width: parent.width
                        height: Math.round(width * 0.42)
                        Preview {
                            anchors.fill: parent
                            preset: card.shown
                        }
                        MouseArea {
                            id: cardMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.pick(card.shown.name)
                            onDoubleClicked: root.applyNamed(card.shown.name)
                        }
                    }
                    Txt {
                        width: parent.width
                        text: card.modelData.name
                        font.family: Theme.fontDisplay
                        font.pixelSize: Theme.fontNormal + 1
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Flow {
                        width: parent.width
                        spacing: 6
                        Repeater {
                            // variants show when asked for, or when one of them is the look in use
                            model: card.members.length > 1 && (root.showVariants || (card.holdsApplied && Config.presetName !== card.modelData.name)) ? card.members : []
                            Choice { required property var modelData; name: modelData.name }
                        }
                    }
                }
            }
        }
    }

    Btn {
        visible: root.variantCount > 0
        flat: true
        label: root.showVariants ? "Hide the variants" : "Show the variants (" + root.variantCount + ")"
        onClicked: root.showVariants = !root.showVariants
    }

    // a preset that draws every icon in its ink (GHOST and its variants): keep that, or the colour icons, or the system's
    readonly property bool monoChosen: {
        const p = chosen || Settings.presets.find(x => x.name === Config.presetName)
        return !!(p && p.values && p.values["config.iconStyle"] === "mono")
    }
    Row {
        visible: root.monoChosen
        spacing: 4
        Txt { text: Theme.say("ICONS"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true; anchors.verticalCenter: parent.verticalCenter; rightPadding: 6 }
        Repeater {
            model: ["preset", "icons", "system"]
            Btn {
                required property string modelData
                label: Pages.option(modelData, "presetIcons")
                active: Config.presetIcons === modelData
                onClicked: Settings.set(Settings.schema.find(i => i.target === "config" && i.key === "presetIcons"), modelData)
            }
        }
    }

    // ---- your own presets
    Txt {
        visible: root.mine
        text: "Your presets"
        color: Theme.fgDim
        font.pixelSize: Theme.fontSmall
        font.bold: true
        topPadding: 6
    }
    Flow {
        visible: root.mine && Settings.customPresets.length > 0
        width: root.width
        spacing: 6
        Repeater {
            model: root.mine ? Settings.customPresets : []
            Choice { required property var modelData; name: modelData.name }
        }
    }
    Rectangle {
        visible: root.mine
        width: root.width
        implicitHeight: mineRow.implicitHeight + 20
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim
        RowLayout {
            id: mineRow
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
                    clip: true
                    text: root.customName
                    onTextChanged: root.customName = text
                    color: Theme.fg
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSmall
                    selectByMouse: true
                    Txt { visible: parent.text === ""; text: "Name for the current look"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            Btn {
                label: "Save current look"
                enabled: root.customName.trim() !== ""
                onClicked: if (Settings.saveCustomPreset(root.customName)) {
                    root.customName = ""
                    nameInput.text = ""
                }
            }
            Btn {
                label: "Delete " + (root.chosen && root.chosen.custom === true ? root.chosen.name : "")
                danger: true
                confirm: true
                enabled: root.chosen !== null && root.chosen.custom === true
                onClicked: if (root.chosen && Settings.deleteCustomPreset(root.chosen.name)) root.picked = -1
            }
        }
    }
    Txt {
        visible: root.mine
        width: root.width
        wrapMode: Text.Wrap
        color: Theme.fgFaint
        font.pixelSize: Math.max(9, Theme.fontSmall - 1)
        text: "Every preset is written out in full, so applying one always lands on the same desktop, whatever was set before. "
            + "What you change afterwards is listed under My changes."
    }
}
