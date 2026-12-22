// SettingRow.qml — one setting in the settings window: what it is on the left, its control on the right (KDE / COSMIC
// style). A setting that differs from the applied preset has a mark at the left edge and a button that puts the preset's
// value back. Switches flip from anywhere on the row; long lists of choices and the font and icon pickers open below it.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import qs.config
import qs.services
import qs.components
import "settingsPages.js" as Pages

Rectangle {
    id: row
    property var item: ({})
    property bool showPage: false          // search results: say which page the setting lives on
    property bool showPreset: false        // "From other presets": say which preset brought it

    readonly property var d: Pages.describe(item)
    readonly property string reason: Settings.unmet(item)
    readonly property string preset: Pages.presetOf(item)
    readonly property bool dirty: Settings.differs(item)
    readonly property var value: item.type === "icon" && Config.iconStyle !== "theme" ? "@" + Config.iconStyle
        : item.type === "shellicon" ? (Config.shellIconTheme === "" ? "@kde" : Config.shellIconTheme) : Settings.get(item)
    readonly property bool isBool: item.type === "bool"
    readonly property bool isNumber: item.type === "int" || item.type === "real"
    readonly property bool isText: item.type === "string" || item.type === "list" || item.type === "color"
    readonly property bool modules: item.type === "modules"
    readonly property bool searchPicker: item.type === "font" || item.type === "icon" || item.type === "shellicon"
    readonly property var pickerValues: item.type === "icon" ? Settings.iconChoices : item.type === "shellicon" ? Settings.shellIconChoices : Settings.fontFamilies
    // long or numerous options do not fit as a row of buttons: they open below
    readonly property bool bigEnum: item.type === "enum" && (item.options.length > 4 || item.options.some(o => String(o).length > 9))
    property bool expanded: false
    property string pickerQuery: ""
    function pickerLabel(v) { return v && typeof v === "object" ? String(v.label || v.value) : String(v) }
    function pickerValue(v) { return v && typeof v === "object" ? String(v.value) : String(v) }
    readonly property string pickerCurrentLabel: {
        if (!searchPicker || fontPicker) return String(row.value)
        const found = pickerValues.find(v => pickerValue(v) === String(row.value))
        return found ? pickerLabel(found) : String(row.value)
    }
    readonly property bool fontPicker: item.type === "font"
    readonly property var pickerMatches: !expanded || !searchPicker ? [] : pickerValues.filter(v => {
        const q = pickerQuery.toLowerCase()
        return q === "" || pickerLabel(v).toLowerCase().indexOf(q) >= 0 || pickerValue(v).toLowerCase().indexOf(q) >= 0
    }).slice(0, fontPicker ? pickerValues.length : 80)
    function optionLabel(o) { return Pages.option(o, item.key) }
    function pick(v) {
        if (item.type === "icon") Settings.chooseIcons(v)
        else if (item.type === "shellicon") Settings.chooseShellIcons(v)
        else Settings.set(item, v)
        expanded = false
        pickerQuery = ""
    }

    enabled: reason === ""
    implicitHeight: line.height + (modGrid.visible ? modGrid.implicitHeight + 12 : 0)
        + (optsFlow.visible ? optsFlow.implicitHeight + 12 : 0) + (pickerBox.visible ? pickerBox.implicitHeight + 12 : 0)
        + (swatches.visible ? swatches.implicitHeight + 12 : 0) + (choiceRow.visible ? choiceRow.implicitHeight + 12 : 0)
        + (sourceRow.visible ? sourceRow.implicitHeight + subscriptions.height + 24 : 0)
    color: "transparent"

    Rectangle {
        anchors.fill: parent
        anchors.margins: 3
        radius: Math.min(Theme.radius, 6)
        color: Theme.bgRaised
        visible: row.isBool && rowMouse.containsMouse && row.enabled
    }
    MouseArea {
        id: rowMouse
        anchors.fill: parent
        hoverEnabled: row.isBool
        acceptedButtons: row.isBool ? Qt.LeftButton : Qt.NoButton
        cursorShape: row.isBool ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: { Settings.set(row.item, !row.value) }
    }
    Rectangle {                                    // changed: differs from the applied preset
        visible: row.dirty
        x: 3
        y: 10
        width: 3
        height: line.height - 20
        radius: Theme.radius > 0 ? 1.5 : 0
        color: Theme.accent
    }

    RowLayout {
        id: line
        x: 14
        width: parent.width - 26
        height: Math.max(row.modules ? 36 : 44, texts.implicitHeight + 18)
        spacing: 12

        // what it is: a plain Column, so a wrapped description cannot make the row's layout chase its own height
        Column {
            id: texts
            Layout.fillWidth: true
            Layout.preferredWidth: 100
            Layout.alignment: Qt.AlignVCenter
            spacing: 2
            Row {
                width: parent.width
                spacing: 6
                Txt {
                    id: titleText
                    width: Math.min(implicitWidth, parent.width - (presetTag.visible ? presetTag.width + 6 : 0))
                    text: row.d.title
                    color: row.enabled ? Theme.fg : Theme.fgFaint
                    font.pixelSize: Theme.fontNormal
                    elide: Text.ElideRight
                }
                Rectangle {
                    id: presetTag
                    visible: row.showPreset && row.preset !== ""
                    anchors.verticalCenter: titleText.verticalCenter
                    width: tagText.implicitWidth + 10
                    height: tagText.implicitHeight + 2
                    radius: Math.min(Theme.radius, 3)
                    color: "transparent"
                    border.width: 1
                    border.color: Theme.lineDim
                    Txt { id: tagText; anchors.centerIn: parent; text: row.preset; color: Theme.fgDim; font.pixelSize: 9 }
                }
            }
            Txt {
                width: parent.width
                visible: text !== ""
                text: [row.showPage ? Pages.title(Pages.pageOf(row.item)) : "", row.reason !== "" ? row.reason : row.d.note].filter(s => s !== "").join("  ·  ")
                color: row.reason !== "" ? Theme.amber : Theme.fgDim
                font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                wrapMode: Text.Wrap
            }
        }

        Btn {                                      // back to the preset's value
            visible: row.dirty
            label: "↺"
            flat: true
            fontSize: Theme.fontNormal
            Accessible.name: "Reset to " + (Config.presetName || "default")
            onClicked: Settings.restore(row.item)
        }

        SettingSwitch {
            visible: row.isBool
            Accessible.name: row.d.title
            checked: !!row.value
            onToggled: Settings.set(row.item, !row.value)
        }

        // short choices: a segmented row
        Row {
            visible: row.item.type === "enum" && !row.bigEnum
            spacing: 4
            Repeater {
                model: row.item.type === "enum" && !row.bigEnum ? row.item.options : []
                Btn {
                    required property var modelData
                    label: row.optionLabel(modelData)
                    active: String(row.value) === String(modelData)
                    onClicked: Settings.set(row.item, modelData)
                }
            }
        }

        // long choices, fonts and icon themes: a drop-down that opens below the row
        SettingCombo {
            visible: row.bigEnum || row.searchPicker
            Accessible.name: row.d.title + ", " + text
            Layout.preferredWidth: 220
            text: row.searchPicker ? row.pickerCurrentLabel : row.optionLabel(row.value)
            open: row.expanded
            onToggled: row.expanded = !row.expanded
        }

        SettingSlider {
            visible: row.isNumber
            accessibleLabel: row.d.title
            value: Number(row.value)
            from: row.item.min || 0
            to: row.item.max === undefined ? 1 : row.item.max
            stepSize: row.item.step || (row.item.type === "real" ? 0.05 : 1)
            decimal: row.item.type === "real"
            percent: row.item.type === "real" && (row.item.min || 0) >= 0 && row.item.max <= 1
            unit: row.d.unit
            onMoved: v => Settings.set(row.item, v)
        }

        // text, lists and colours
        RowLayout {
            visible: row.isText
            spacing: 6
            Rectangle {
                visible: row.item.type === "color"
                implicitWidth: 24
                implicitHeight: 24
                radius: Math.min(Theme.radius, 4)
                color: row.item.type === "color" ? row.value : "transparent"
                border.width: row.expanded && row.item.type === "color" ? 2 : 1
                border.color: row.expanded && row.item.type === "color" ? Theme.accent : Theme.line
                Accessible.role: Accessible.Button
                Accessible.name: "Pick a colour"
                MouseArea {                              // a click opens the colours to pick from: nothing has to be typed
                    anchors.fill: parent
                    anchors.margins: -3
                    cursorShape: Qt.PointingHandCursor
                    onClicked: row.expanded = !row.expanded
                }
            }
            Rectangle {
                Layout.preferredWidth: row.item.type === "color" ? 130 : 240
                implicitHeight: 26
                radius: Math.min(Theme.radius, 4)
                color: Theme.bg
                border.width: 1
                border.color: field.activeFocus ? Theme.accent : Theme.lineDim
                TextInput {
                    id: field
                    anchors.fill: parent
                    anchors.leftMargin: 7
                    anchors.rightMargin: 7
                    verticalAlignment: Text.AlignVCenter
                    clip: true
                    color: Theme.fg
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSmall
                    selectByMouse: true
                    selectionColor: Theme.accent
                    selectedTextColor: Theme.onAccent
                    text: String(row.value)
                    onEditingFinished: if (text !== String(row.value)) Settings.set(row.item, text)
                    Connections {
                        target: row
                        function onValueChanged() { if (!field.activeFocus) field.text = String(row.value) }
                    }
                }
            }
            // a folder is picked in the desktop's dialog, not typed (ROADMAP 84)
            Btn {
                visible: !!row.item.folder
                label: folderPick.running ? "…" : "Choose…"
                enabled: !folderPick.running
                onClicked: { folderPick.command = ["sh", Quickshell.shellPath("scripts/pick-folder.sh"), String(row.value), row.item.label]; folderPick.running = true }
                Process {
                    id: folderPick
                    stdout: StdioCollector {
                        onStreamFinished: {
                            const home = Quickshell.env("HOME") || ""
                            let f = text.trim()
                            if (f === "") return
                            if (home !== "" && (f === home || f.indexOf(home + "/") === 0)) f = "~" + f.slice(home.length)
                            Settings.set(row.item, f)
                        }
                    }
                }
            }
        }
    }

    // a list of files and folders (the calendars): each one a chip to take out, more added through the desktop's dialog
    readonly property var sourceList: row.item.sources ? String(row.value).split(",").map(x => x.trim()).filter(x => x !== "") : []
    function addSource(path) {
        const home = Quickshell.env("HOME") || ""
        let f = String(path).trim()
        if (f === "" || f.indexOf(",") >= 0) return
        if (home !== "" && (f === home || f.indexOf(home + "/") === 0)) f = "~" + f.slice(home.length)
        if (sourceList.indexOf(f) < 0) Settings.set(row.item, sourceList.concat([f]).join(", "))
    }
    Flow {
        id: sourceRow
        visible: !!row.item.sources
        anchors.top: line.bottom
        x: 14
        width: parent.width - 28
        spacing: 5
        Repeater {
            model: row.sourceList
            Rectangle {
                id: src
                required property string modelData
                width: srcRow.implicitWidth + 14; height: 26
                radius: Math.min(Theme.radius, 6)
                color: Theme.bg; border.width: 1; border.color: Theme.lineDim
                Row {
                    id: srcRow
                    anchors.centerIn: parent
                    spacing: 6
                    Txt { text: src.modelData; font.pixelSize: Theme.fontSmall - 1 }
                    Txt { text: Theme.gClose; color: Theme.fgDim; font.pixelSize: Theme.fontSmall - 1; Accessible.name: "Take out"
                          TapHandler { onTapped: Settings.set(row.item, row.sourceList.filter(x => x !== src.modelData).join(", ")) } }
                }
            }
        }
        Btn { label: sourcePick.running ? "…" : "Add a file…"; fontSize: Theme.fontSmall - 1; enabled: !sourcePick.running
              onClicked: { sourcePick.command = ["sh", Quickshell.shellPath("scripts/pick-file.sh"), "", row.item.label]; sourcePick.running = true } }
        Btn { label: "Add a folder…"; fontSize: Theme.fontSmall - 1; enabled: !sourcePick.running
              onClicked: { sourcePick.command = ["sh", Quickshell.shellPath("scripts/pick-folder.sh"), "", row.item.label]; sourcePick.running = true } }
        Process { id: sourcePick; stdout: StdioCollector { onStreamFinished: row.addSource(text) } }
    }

    Loader {
        id: subscriptions
        active: !!row.item.sources
        anchors.top: sourceRow.bottom; anchors.topMargin: 10
        x: 14; width: parent.width - 28
        sourceComponent: CalendarFeeds {}
    }

    // the usual answers to a typed setting, one click each; a time format shows what it gives now
    Flow {
        id: choiceRow
        visible: !!row.item.choices && row.item.choices.length > 0
        anchors.top: line.bottom
        x: 14
        width: parent.width - 28
        spacing: 4
        Repeater {
            model: row.item.choices || []
            Btn {
                required property var modelData
                label: modelData === "" ? "none" : row.item.example === "time" ? Qt.formatDateTime(new Date(), modelData) : modelData
                fontSize: Theme.fontSmall - 1
                flat: true
                active: String(row.value) === modelData
                onClicked: Settings.set(row.item, modelData)
            }
        }
    }

    // the bar's (or the control centre's) modules: one toggle each
    Flow {
        id: modGrid
        visible: row.modules
        anchors.top: line.bottom
        x: 14
        width: parent.width - 28
        spacing: 4
        Repeater {
            model: row.modules ? Settings.modulesFor(row.item) : []
            Btn {
                required property var modelData
                label: modelData.label
                active: Settings.hasModule(row.item, modelData.key)
                onClicked: Settings.toggleModule(row.item, modelData.key)
            }
        }
    }

    // a colour is picked, not typed: the colours of the look in use first (so things stay in one family), then every hue
    // in five tones, then the greys. The field beside the swatch still takes a code for the one that is not here.
    readonly property var tones: [[0.86, 0.80], [0.70, 0.66], [0.80, 0.52], [0.72, 0.38], [0.60, 0.24]]      // [saturation, lightness]
    readonly property var colourGrid: {
        if (item.type !== "color" || !expanded) return []
        const out = []
        for (const k of ["bg", "bgAlt", "bgRaised", "surface", "fg", "fgDim", "fgFaint", "line", "lineDim", "accent", "amber", "critical"])
            out.push(String(Theme[k]))
        for (const t of tones) for (let h = 0; h < 12; h++) out.push(String(Qt.hsla(h / 12, t[0], t[1], 1)))
        for (let i = 0; i < 12; i++) out.push(String(Qt.hsla(0, 0, i / 11, 1)))
        return out
    }
    Grid {
        id: swatches
        visible: row.expanded && row.item.type === "color"
        anchors.top: line.bottom
        x: 14
        columns: 12
        spacing: 4
        Repeater {
            model: row.colourGrid
            Rectangle {
                required property string modelData
                width: 26; height: 22
                radius: Math.min(Theme.radius, 3)
                color: modelData
                border.width: String(row.value).toLowerCase() === modelData.toLowerCase() ? 2 : 1
                border.color: String(row.value).toLowerCase() === modelData.toLowerCase() ? Theme.fg : Theme.lineDim
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { Settings.set(row.item, parent.modelData); row.expanded = false }
                }
            }
        }
    }

    Flow {
        id: optsFlow
        visible: row.expanded && !row.searchPicker && row.item.type !== "color"
        anchors.top: line.bottom
        x: 14
        width: parent.width - 28
        spacing: 4
        Repeater {
            model: row.expanded && !row.searchPicker && row.item.type !== "color" ? row.item.options : []
            Btn {
                required property var modelData
                label: row.optionLabel(modelData)
                active: String(row.value) === String(modelData)
                onClicked: { Settings.set(row.item, modelData); row.expanded = false }
            }
        }
    }

    Column {
        id: pickerBox
        visible: row.searchPicker && row.expanded
        anchors.top: line.bottom
        x: 14
        width: parent.width - 28
        spacing: 6

        Rectangle {
            width: parent.width
            height: 28
            radius: Math.min(Theme.radius, 4)
            color: Theme.bg
            border.width: 1
            border.color: pickerSearch.activeFocus ? Theme.accent : Theme.lineDim
            TextInput {
                id: pickerSearch
                anchors.fill: parent
                anchors.leftMargin: 8
                verticalAlignment: TextInput.AlignVCenter
                color: Theme.fg
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
                selectByMouse: true
                text: row.pickerQuery
                Accessible.name: row.fontPicker ? "Find a font" : "Find an icon theme"
                onTextChanged: {
                    row.pickerQuery = text
                    if (row.fontPicker) samples.selectFirst()
                }
                onVisibleChanged: if (visible) forceActiveFocus()
                Keys.onEscapePressed: row.expanded = false
                Keys.onPressed: ev => {
                    if (row.fontPicker && (ev.key === Qt.Key_Up || ev.key === Qt.Key_Down))
                        samples.step(ev.key === Qt.Key_Down ? 1 : -1)
                    else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) {
                        if (row.fontPicker) samples.choose()
                        else if (row.pickerMatches.length) row.pick(row.pickerValue(row.pickerMatches[0]))
                    } else return
                    ev.accepted = true
                }
                Txt {
                    visible: parent.text === ""
                    text: row.item.type === "icon" || row.item.type === "shellicon" ? "Search icon themes…" : "Search installed fonts…"
                    color: Theme.fgFaint
                    font.pixelSize: Theme.fontSmall
                    height: parent.height
                }
            }
        }
        RowLayout {
            visible: row.fontPicker
            width: parent.width
            Txt {
                Layout.fillWidth: true
                text: row.pickerMatches.length ? row.pickerMatches.length + " families  ·  ↑ ↓ to browse, Enter to apply" : "No matching fonts"
                color: Theme.fgDim
                elide: Text.ElideRight
            }
            Btn { label: "Refresh fonts"; onClicked: Settings.refreshFonts() }
        }
        FontSamples {
            id: samples
            visible: row.fontPicker && count > 0
            width: parent.width
            model: row.fontPicker ? row.pickerMatches : []
            currentFamily: row.fontPicker ? String(row.value) : ""
            interfaceFamily: Theme.font
            ink: Theme.fg
            muted: Theme.fgDim
            accent: Theme.accent
            pointPixels: Math.max(16, Math.min(26, row.item.key === "fontDisplay" ? Theme.fontLarge : Theme.fontNormal))
            sample: row.item.key === "terminalFont" ? "0O 1lI  []{}  =>  ~/src  󰆍" : "Zażółć gęślą jaźń  ·  Aa 0123"
            onPicked: family => row.pick(family)
        }
        Flow {
            width: parent.width
            spacing: 4
            Repeater {
                model: row.fontPicker ? [] : row.pickerMatches
                Btn {
                    required property var modelData
                    label: row.pickerLabel(modelData)
                    active: String(row.value) === row.pickerValue(modelData)
                    onClicked: row.pick(row.pickerValue(modelData))
                }
            }
        }
        Txt {
            visible: !row.fontPicker && row.pickerMatches.length === 80
            text: "Showing the first 80 matches; type to narrow the list"
            color: Theme.fgFaint
            font.pixelSize: 9
        }
    }
}
