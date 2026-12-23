import QtQuick
import qs.config
import QtQuick.Layouts
import QtQuick.Controls.Basic as Controls
import qs.services
import "settingsPages.js" as Pages

// CIRRUS control panel presentation only: values and persistence belong to Settings.
RowLayout {
    id: root
    required property var setting
    required property var value
    property bool dirty: false
    property var choices: []
    readonly property bool searchable: setting.type === "font" || setting.type === "icon" || setting.type === "shellicon"
    function choiceValue(entry) { return entry && typeof entry === "object" ? String(entry.value) : String(entry) }
    function choiceLabel(entry) { return entry && typeof entry === "object" ? String(entry.label || entry.value) : String(entry) }
    function textValue() { return Array.isArray(value) ? value.join(", ") : String(value ?? "") }
    signal edited(var nextValue)
    signal resetRequested()
    spacing: 12
    implicitHeight: Math.max(36, label.implicitHeight + 12)
    Text {
        id: label
        Layout.fillWidth: true
        Layout.minimumWidth: 100
        textFormat: Text.PlainText
        text: root.setting.label
        wrapMode: Text.WordWrap
        color: root.enabled ? Theme.aeroInk : Theme.aeroInkDim
        font.family: "Noto Sans"
        font.pixelSize: 12
    }
    Controls.CheckBox {
        visible: root.setting.type === "bool"
        checked: root.value === true || root.value === "true"
        Accessible.name: root.setting.label
        onToggled: { root.edited(checked) }
        indicator: Rectangle {
            implicitWidth: 15; implicitHeight: 15
            x: 4; y: (parent.height - height) / 2
            color: parent.down ? Theme.aeroHot : Theme.aeroField
            border.color: parent.activeFocus ? "#0078d7" : (Theme.lightInk ? Theme.line : "#7b8b99")
            radius: 1
            Text { anchors.centerIn: parent; text: "✓"; visible: parent.parent.checked; color: Theme.lightInk ? Theme.fg : "#234f73"; font.pixelSize: 13 }
        }
    }
    Controls.ComboBox {
        id: choice
        visible: root.setting.type === "enum" || root.searchable
        Layout.preferredWidth: Math.min(230, root.width * 0.45)
        model: root.searchable ? root.choices.map(root.choiceLabel) : (visible ? root.setting.options.map(o => Pages.option(o, root.setting.key)) : [])
        editable: root.searchable
        selectTextByMouse: true
        inputMethodHints: Qt.ImhNoPredictiveText
        onAccepted: {
            const found = model.findIndex(entry => String(entry).toLowerCase() === editText.toLowerCase())
            if (found >= 0) root.edited(root.choiceValue(root.choices[found]))
            else editText = currentText
        }
        currentIndex: root.searchable ? root.choices.findIndex(entry => root.choiceValue(entry) === String(root.value)) : visible ? root.setting.options.indexOf(root.value) : -1
        Accessible.name: root.setting.label
        onActivated: root.edited(root.searchable ? root.choiceValue(root.choices[index]) : root.setting.options[index])
        indicator: Text { x: choice.width - width - 9; y: (choice.height - height) / 2; text: "▾"; color: Theme.lightInk ? Theme.fgDim : "#334455"; font.pixelSize: 14 }
        font.family: "Noto Sans"
        font.pixelSize: 12
        palette.text: Theme.aeroInk
        palette.buttonText: Theme.aeroInk
        palette.base: Theme.aeroField
        palette.highlight: Theme.lightInk ? Theme.aeroHot : "#cce8ff"
        palette.highlightedText: Theme.aeroInk
        background: Rectangle {
            implicitHeight: 27
            radius: 2
            border.color: choice.activeFocus ? "#0078d7" : Theme.aeroFieldEdge
            gradient: Gradient { GradientStop { position: 0; color: Theme.aeroField } GradientStop { position: 1; color: Theme.aeroFieldLow } }
        }
    }
    Controls.SpinBox {
        id: number
        visible: root.setting.type === "int" || root.setting.type === "real"
        readonly property int factor: root.setting.type === "real" ? 1000 : 1
        Layout.preferredWidth: 150
        from: Math.round((root.setting.min || 0) * factor)
        to: Math.round((root.setting.max === undefined ? 100 : root.setting.max) * factor)
        stepSize: Math.max(1, Math.round((root.setting.step || 1) * factor))
        value: Math.round(Number(root.value) * factor)
        editable: true
        implicitHeight: 28
        leftPadding: 6
        rightPadding: 24
        up.indicator: Rectangle {
            x: number.width - width; y: 0; width: 20; height: number.height / 2
            color: number.up.pressed ? Theme.aeroHot : Theme.lightInk ? Theme.bgAlt : "#e8edf2"
            border.color: Theme.aeroFieldEdge
            Text { anchors.centerIn: parent; text: "▴"; color: Theme.lightInk ? Theme.fgDim : "#334455"; font.pixelSize: 10 }
        }
        down.indicator: Rectangle {
            x: number.width - width; y: number.height / 2; width: 20; height: number.height / 2
            color: number.down.pressed ? Theme.aeroHot : Theme.lightInk ? Theme.bgAlt : "#e8edf2"
            border.color: Theme.aeroFieldEdge
            Text { anchors.centerIn: parent; text: "▾"; color: Theme.lightInk ? Theme.fgDim : "#334455"; font.pixelSize: 10 }
        }
        Accessible.name: root.setting.label
        onValueModified: root.edited(value / factor)
        textFromValue: function(value, locale) { return Number(value / factor).toLocaleString(locale, 'f', factor === 1 ? 0 : 3).replace(/([.,]\d*?)0+$/, '$1').replace(/[.,]$/, '') }
        valueFromText: function(text, locale) { return Math.round(Number.fromLocaleString(locale, text) * factor) }
        validator: DoubleValidator { bottom: Math.min(number.from, number.to) / number.factor; top: Math.max(number.from, number.to) / number.factor; decimals: number.factor === 1 ? 0 : 3; locale: number.locale.name }
        font.family: "Noto Sans"
        font.pixelSize: 12
        palette.text: Theme.aeroInk
        palette.buttonText: Theme.aeroInk
        background: Rectangle { implicitHeight: 27; color: Theme.aeroField; border.color: number.activeFocus ? "#0078d7" : Theme.aeroFieldEdge }
    }
    Controls.TextField {
        id: field
        objectName: "aeroTextField"
        visible: ["string", "list", "color"].indexOf(root.setting.type) >= 0
        Layout.preferredWidth: Math.min(260, root.width * 0.48)
        text: root.textValue()
        selectByMouse: true
        color: Theme.aeroInk
        selectionColor: "#3399ff"
        selectedTextColor: "white"
        font.family: "Noto Sans"
        font.pixelSize: 12
        Accessible.name: root.setting.label
        readonly property bool validColor: root.setting.type !== "color" || /^(#(?:[0-9a-f]{6}|[0-9a-f]{8})|transparent)$/i.test(text)
        function commit() {
            if (validColor && text !== root.textValue()) root.edited(text)
        }
        onEditingFinished: commit()
        Keys.onEscapePressed: event => { text = root.textValue(); event.accepted = true }
        Connections {
            target: root
            function onValueChanged() { if (!field.activeFocus) field.text = root.textValue() }
        }
        background: Rectangle {
            implicitHeight: 28
            color: Theme.aeroField
            border.color: !field.validColor ? "#b3261e" : field.activeFocus ? "#0078d7" : Theme.aeroFieldEdge
            radius: 1
        }
        Controls.ToolTip.visible: hovered && !validColor
        Controls.ToolTip.text: "Enter #RRGGBB or #AARRGGBB"
    }
    Rectangle {
        visible: root.setting.type === "color"
        Layout.preferredWidth: 20
        Layout.preferredHeight: 20
        color: field.validColor && visible ? field.text : "transparent"
        border.color: Theme.aeroFieldEdge
    }
    Controls.Button {
        visible: root.dirty
        text: "Restore"
        Accessible.name: "Restore " + root.setting.label
        onClicked: root.resetRequested()
        font.pixelSize: 11
    }
}
