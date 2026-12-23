// OwnPalettes.qml — Settings → Colours: palettes of your own (ROADMAP 79; the user, 2026-12-10: "make your own, with a
// live preview"). The colours on this page are live: change one and the whole shell wears it at once. This card keeps
// what you arrived at under a name, shows it as a small mock of a window, and lists the ones you kept: a click wears one
// (it joins the theme switch and the cycle key), ✕ forgets it. START FROM picks any palette to begin with.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 8
    readonly property var own: Themes.ownPacks
    readonly property bool taken: Themes.packs.some(p => p.name === nameField.text.trim().toUpperCase()) && !own.some(p => p.name === nameField.text.trim().toUpperCase())

    Txt { leftPadding: 2; text: "Your own palettes"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    Rectangle {
        width: root.width
        implicitHeight: box.implicitHeight + 24
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim

        RowLayout {
            id: box
            x: 12; y: 12
            width: parent.width - 24
            spacing: 16

            Rectangle {                            // the colours as they are now, as a window would wear them
                Layout.preferredWidth: 210
                Layout.preferredHeight: 128
                Layout.alignment: Qt.AlignTop
                color: Theme.bg
                border.width: 1; border.color: Theme.line
                radius: Math.min(Theme.radius, 8)
                clip: true
                Accessible.name: "Preview of the colours"
                Rectangle { width: parent.width; height: 22; color: Theme.bgRaised
                    Text { x: 8; anchors.verticalCenter: parent.verticalCenter; text: "Window"; color: Theme.fg; font.family: Theme.font; font.pixelSize: 10; font.bold: true }
                    Row { anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                        Rectangle { width: 7; height: 7; radius: 4; color: Theme.amber }
                        Rectangle { width: 7; height: 7; radius: 4; color: Theme.critical } }
                }
                Column {
                    x: 10; y: 30; spacing: 3
                    Text { text: "Text you read"; color: Theme.fg; font.family: Theme.font; font.pixelSize: 11 }
                    Text { text: "dim text"; color: Theme.fgDim; font.family: Theme.font; font.pixelSize: 10 }
                    Text { text: "faint text"; color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: 10 }
                }
                Rectangle { x: 112; y: 32; width: 86; height: 40; color: Theme.bgAlt; border.width: 1; border.color: Theme.lineDim }
                Rectangle { x: 10; y: 94; width: 62; height: 22; radius: 3; color: Theme.accent
                    Text { anchors.centerIn: parent; text: "Accent"; color: Theme.onAccent; font.family: Theme.font; font.pixelSize: 10; font.bold: true } }
                Text { x: 82; y: 98; text: "error"; color: Theme.critical; font.family: Theme.font; font.pixelSize: 10 }
                Text { x: 118; y: 98; text: "warning"; color: Theme.amber; font.family: Theme.font; font.pixelSize: 10 }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8
                Txt {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: "Change any colour below: the shell wears it at once, and so does this window. When it is right, give it a name."
                    color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Rectangle {
                        Layout.preferredWidth: 180
                        Layout.preferredHeight: 28
                        radius: Math.min(Theme.radius, 4)
                        color: Theme.bg
                        border.width: 1
                        border.color: root.taken ? Theme.critical : nameField.activeFocus ? Theme.accent : Theme.lineDim
                        TextInput {
                            id: nameField
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            verticalAlignment: TextInput.AlignVCenter
                            color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                            clip: true
                            maximumLength: 24
                            Accessible.name: "Name of the palette"
                            onAccepted: root.keep()
                            Txt { anchors.fill: parent; verticalAlignment: Text.AlignVCenter; visible: nameField.text === ""; text: "a name for it"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
                        }
                    }
                    Btn { label: root.own.some(p => p.name === nameField.text.trim().toUpperCase()) ? "Keep again" : "Keep"; enabled: nameField.text.trim() !== "" && !root.taken; onClicked: root.keep() }
                    Txt { visible: root.taken; text: "that name is a built-in palette's"; color: Theme.critical; font.pixelSize: Theme.fontSmall - 1 }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: root.own
                        Rectangle {
                            id: chip
                            required property var modelData
                            readonly property bool worn: Themes.current === modelData.name
                            width: chipRow.implicitWidth + 16
                            height: 30
                            radius: Math.min(Theme.radius, 6)
                            color: chipHover.hovered ? Theme.bgRaised : Theme.bg
                            border.width: worn ? 2 : 1
                            border.color: worn ? Theme.accent : Theme.lineDim
                            HoverHandler { id: chipHover }
                            TapHandler { onTapped: Themes.apply(chip.modelData.name) }
                            RowLayout {
                                id: chipRow
                                anchors.centerIn: parent
                                spacing: 6
                                Row { spacing: 1
                                    Repeater { model: ["bg", "fg", "accent", "critical", "amber"]
                                        Rectangle { required property string modelData; width: 8; height: 14; color: chip.modelData.colors[modelData]; border.width: 1; border.color: Theme.lineDim } } }
                                Txt { text: chip.modelData.name; font.pixelSize: Theme.fontSmall }
                                Txt { text: Theme.gClose; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; Accessible.name: "Forget this palette"
                                      MouseArea { anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.PointingHandCursor; onClicked: Themes.forgetOwn(chip.modelData.name) } }
                            }
                        }
                    }
                    Txt { visible: root.own.length === 0; text: "None kept yet."; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
                }
            }
        }
    }
    function keep() {
        const n = nameField.text.trim().toUpperCase()
        if (n === "" || root.taken) return
        Themes.keepOwn(n)
        nameField.text = ""
    }
}
