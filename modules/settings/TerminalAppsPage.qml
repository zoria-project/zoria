// TerminalAppsPage.qml — Settings → Apps → Terminal apps: the terminal programs installed here, each with a switch that
// makes it an application of its own, and a form for one that has no entry (services/TerminalApps.qml).
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 10
    onVisibleChanged: if (visible) TerminalApps.refresh()
    Component.onCompleted: if (visible) TerminalApps.refresh()

    component Field: Rectangle {
        id: field
        property alias text: input.text
        property string hint: ""
        signal accepted()
        implicitHeight: 32
        radius: Math.min(Theme.radius, 8)
        color: Theme.bg
        border.width: 1
        border.color: input.activeFocus ? Theme.accent : Theme.lineDim
        TextInput {
            id: input
            anchors.fill: parent
            anchors.leftMargin: 10; anchors.rightMargin: 10
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            color: Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontNormal
            selectByMouse: true
            selectionColor: Theme.accent
            selectedTextColor: Theme.onAccent
            Accessible.name: field.hint
            onAccepted: field.accepted()
        }
        Txt { visible: input.text === ""; anchors.verticalCenter: parent.verticalCenter; x: 10; text: field.hint; color: Theme.fgFaint }
    }

    Txt {
        width: parent.width
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
        color: Theme.fgDim
        text: "Switched on, a terminal program opens in a window of its own, with its name, its icon and this preset's colours. Switched off, it opens in your terminal."
    }
    Txt {
        width: parent.width
        visible: text !== ""
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
        color: Theme.critical
        text: TerminalApps.status !== "" ? TerminalApps.status : !TerminalApps.terminal ? "Install Alacritty: it draws these windows." : ""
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
                model: TerminalApps.list
                Item {
                    id: row
                    required property var modelData
                    required property int index
                    width: list.width
                    height: 46
                    Rectangle { visible: row.index > 0; width: parent.width - 24; x: 12; height: 1; color: Theme.lineDim }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14; anchors.rightMargin: 12
                        spacing: 10
                        AppIcon {
                            Layout.preferredWidth: 22
                            Layout.preferredHeight: 22
                            source: Icons.resolve(row.modelData.icon, row.modelData.id)
                            fallbackText: row.modelData.name
                        }
                        Column {
                            Layout.fillWidth: true
                            Txt { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: row.modelData.name; font.pixelSize: Theme.fontNormal }
                            Txt {
                                width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText
                                text: row.modelData.comment || (row.modelData.own ? "Added by you" : "Terminal program")
                                color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                            }
                        }
                        Btn { visible: row.modelData.own; label: "Remove"; quiet: true; onClicked: TerminalApps.set(row.modelData, false) }
                        SettingSwitch {
                            visible: !row.modelData.own
                            Accessible.name: row.modelData.name
                            checked: row.modelData.on
                            onToggled: TerminalApps.set(row.modelData, !row.modelData.on)
                        }
                    }
                }
            }
            Item {
                width: list.width
                height: 52
                Rectangle { visible: TerminalApps.list.length > 0; width: parent.width - 24; x: 12; height: 1; color: Theme.lineDim }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14; anchors.rightMargin: 12
                    spacing: 8
                    Field { id: name; Layout.fillWidth: true; Layout.preferredWidth: 2; hint: "Name"; onAccepted: add.clicked() }
                    Field { id: command; Layout.fillWidth: true; Layout.preferredWidth: 3; hint: "Program, for example ncdu /home"; onAccepted: add.clicked() }
                    Btn { id: add; label: "Add"; onClicked: TerminalApps.add(name.text, command.text) }
                }
            }
        }
    }
    Connections { target: TerminalApps; function onAddedChanged() { name.text = ""; command.text = "" } }
}
