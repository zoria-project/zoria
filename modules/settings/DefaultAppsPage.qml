// DefaultAppsPage.qml — Settings → System → Default apps: for each kind of thing (links, mail, folders, a terminal, text,
// pictures, video, music, PDF) the applications installed here that say they open it, each with its icon; a click makes
// one the default. Nothing is typed. The choice is the desktop's, not only the shell's (services/DefaultApps.qml).
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 10
    property string openKey: ""                 // the kind whose choices are unfolded
    property string filter: ""
    onVisibleChanged: if (visible) DefaultApps.refresh()
    Component.onCompleted: if (visible) DefaultApps.refresh()

    Txt {
        width: parent.width
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
        color: Theme.fgDim
        text: "Pick from what is installed. The choice is kept where every program looks for it (mimeapps.list), so links, files "
            + "and folders open in it from anywhere. A viewer or player takes every kind of picture, sound or film it says it opens. "
            + "The terminal and the file manager are also what the shell's own keys start."
    }
    Txt {
        width: parent.width
        visible: DefaultApps.status !== ""
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
        color: Theme.critical
        text: DefaultApps.status
    }

    Rectangle {
        width: root.width
        implicitHeight: list.implicitHeight
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim

        Column {
            id: list
            width: parent.width
            Repeater {
                model: DefaultApps.order.filter(k => DefaultApps.kinds[k] !== undefined)
                Column {
                    id: kindRow
                    required property string modelData
                    required property int index
                    readonly property var kind: DefaultApps.kinds[modelData]
                    readonly property var chosen: DefaultApps.choice(modelData)
                    readonly property bool unfolded: root.openKey === modelData
                    readonly property var shownChoices: {
                        const f = root.filter.trim().toLowerCase()
                        return !unfolded ? [] : f === "" ? kind.choices : kind.choices.filter(c => c.name.toLowerCase().indexOf(f) >= 0)
                    }
                    width: list.width

                    Rectangle { width: parent.width; height: 1; color: Theme.lineDim; visible: kindRow.index > 0 }
                    Item {
                        width: parent.width
                        height: 46
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 14
                            anchors.rightMargin: 10
                            spacing: 10
                            Txt { Layout.fillWidth: true; text: kindRow.kind.label; font.pixelSize: Theme.fontNormal }
                            Rectangle {
                                Layout.preferredWidth: Math.min(280, kindRow.width * 0.55)
                                Layout.preferredHeight: 30
                                radius: Math.min(Theme.radius, 4)
                                color: pick.containsMouse || kindRow.unfolded ? Theme.bgRaised : Theme.bg
                                border.width: 1
                                border.color: kindRow.unfolded ? Theme.accent : Theme.lineDim
                                opacity: kindRow.kind.choices.length > 0 ? 1 : 0.5
                                Accessible.role: Accessible.ComboBox
                                Accessible.name: kindRow.kind.label + ": " + (kindRow.chosen ? kindRow.chosen.name : "none")
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
                                    anchors.rightMargin: 8
                                    spacing: 8
                                    AppIcon {
                                        visible: kindRow.chosen !== null
                                        Layout.preferredWidth: 18
                                        Layout.preferredHeight: 18
                                        source: kindRow.chosen ? Icons.resolve(kindRow.chosen.icon, kindRow.chosen.id.replace(/\.desktop$/, "")) : ""
                                        fallbackText: kindRow.chosen ? kindRow.chosen.name : ""
                                    }
                                    Txt {
                                        Layout.fillWidth: true
                                        elide: Text.ElideRight
                                        text: kindRow.chosen ? kindRow.chosen.name : kindRow.kind.choices.length > 0 ? "choose…" : "nothing installed for this"
                                        color: kindRow.chosen ? Theme.fg : Theme.fgDim
                                        font.pixelSize: Theme.fontSmall
                                    }
                                    Txt { text: kindRow.unfolded ? "▴" : "▾"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                                }
                                MouseArea {
                                    id: pick
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: kindRow.kind.choices.length > 0
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: { root.filter = ""; root.openKey = kindRow.unfolded ? "" : kindRow.modelData }
                                }
                            }
                        }
                    }

                    // the choices, under the row that owns them
                    Column {
                        width: parent.width
                        visible: kindRow.unfolded
                        bottomPadding: 8
                        Rectangle {                               // a filter, when the list is long
                            visible: kindRow.kind.choices.length > 8
                            x: 14
                            width: parent.width - 28
                            height: visible ? 28 : 0
                            radius: Math.min(Theme.radius, 4)
                            color: Theme.bg
                            border.width: 1
                            border.color: finder.activeFocus ? Theme.accent : Theme.lineDim
                            TextInput {
                                id: finder
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                verticalAlignment: TextInput.AlignVCenter
                                color: Theme.fg
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSmall
                                clip: true
                                onTextChanged: root.filter = text
                                onVisibleChanged: if (visible) { text = ""; forceActiveFocus() }
                                Txt { anchors.fill: parent; verticalAlignment: Text.AlignVCenter; visible: finder.text === ""; text: "find an application"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
                            }
                        }
                        Repeater {
                            model: kindRow.shownChoices
                            Rectangle {
                                id: option
                                required property var modelData
                                readonly property bool current: modelData.id === kindRow.kind.current
                                x: 14
                                width: kindRow.width - 28
                                height: 32
                                radius: Math.min(Theme.radius, 4)
                                color: optionMouse.containsMouse ? Theme.bgRaised : "transparent"
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
                                    anchors.rightMargin: 8
                                    spacing: 10
                                    AppIcon {
                                        Layout.preferredWidth: 20
                                        Layout.preferredHeight: 20
                                        source: Icons.resolve(option.modelData.icon, option.modelData.id.replace(/\.desktop$/, ""))
                                        fallbackText: option.modelData.name
                                    }
                                    Txt { Layout.fillWidth: true; elide: Text.ElideRight; text: option.modelData.name; font.pixelSize: Theme.fontSmall; font.bold: option.current }
                                    Txt { visible: option.current; text: "default"; color: Theme.accentInk; font.pixelSize: Theme.fontSmall }
                                }
                                MouseArea {
                                    id: optionMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: { DefaultApps.choose(kindRow.modelData, option.modelData.id); root.openKey = "" }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Txt {
        width: parent.width
        visible: !DefaultApps.loaded
        font.pixelSize: Theme.fontSmall
        color: Theme.fgDim
        text: "looking at what is installed…"
    }
}
