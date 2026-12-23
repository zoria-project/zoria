// PinsPicker.qml — Settings → Dock and launcher: the pinned applications, picked by their icons. What is pinned is a
// row of icons to reorder and take out; under it every installed application, found by typing, pinned at a click.
// Nothing is typed as a desktop file name any more (the list itself is Config.dockPins, or this workspace's own with
// "separate pins on each workspace": services/Pins.qml).
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 8
    property string query: ""
    readonly property var apps: (DesktopEntries.applications.values || []).filter(e => !e.noDisplay).slice()
        .sort((a, b) => String(a.name).localeCompare(String(b.name)))
    readonly property var found: {
        const q = query.trim().toLowerCase()
        const list = q === "" ? apps : apps.filter(e => String(e.name).toLowerCase().indexOf(q) >= 0 || String(e.genericName || "").toLowerCase().indexOf(q) >= 0
                                                    || String(e.id).toLowerCase().indexOf(q) >= 0)
        return list.slice(0, q === "" ? 18 : 48)                 // three rows until something is typed
    }
    function keyOf(entry) {                       // the pin as it is kept: with or without ".desktop", whichever is there already
        const raw = String(entry.id), bare = raw.replace(/\.desktop$/, "")
        return Pins.has(raw) ? raw : Pins.has(bare) ? bare : raw
    }
    function pinned(entry) { const raw = String(entry.id); return Pins.has(raw) || Pins.has(raw.replace(/\.desktop$/, "")) }
    function entryOf(key) { return DesktopEntries.byId(key) || DesktopEntries.byId(String(key).replace(/\.desktop$/, "")) }

    Txt { leftPadding: 2; text: "Pinned applications" + (Pins.perWorkspace ? " (this workspace)" : ""); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
    Rectangle {
        width: root.width
        implicitHeight: box.implicitHeight + 24
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim

        Column {
            id: box
            x: 12; y: 12
            width: parent.width - 24
            spacing: 10

            // what is pinned, in the dock's order
            Flow {
                width: parent.width
                spacing: 6
                Repeater {
                    model: Pins.current
                    Rectangle {
                        id: chip
                        required property string modelData
                        required property int index
                        readonly property var entry: root.entryOf(modelData)
                        width: chipRow.implicitWidth + 14
                        height: 32
                        radius: Math.min(Theme.radius, 6)
                        color: chipHover.hovered ? Theme.bgRaised : Theme.bg
                        border.width: 1
                        border.color: Theme.lineDim
                        HoverHandler { id: chipHover }
                        RowLayout {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 6
                            AppIcon {
                                Layout.preferredWidth: 20
                                Layout.preferredHeight: 20
                                source: Icons.resolve(chip.entry ? chip.entry.icon : "", chip.modelData.replace(/\.desktop$/, ""))
                                fallbackText: chip.entry ? chip.entry.name : chip.modelData
                            }
                            Txt { text: chip.entry ? chip.entry.name : chip.modelData.replace(/\.desktop$/, ""); font.pixelSize: Theme.fontSmall; color: chip.entry ? Theme.fg : Theme.fgDim }
                            Txt {
                                visible: chipHover.hovered && chip.index > 0
                                text: "◂"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                                Accessible.name: "Move earlier"
                                TapHandler { onTapped: Pins.move(chip.modelData, -1) }
                            }
                            Txt {
                                visible: chipHover.hovered && chip.index < Pins.current.length - 1
                                text: "▸"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                                Accessible.name: "Move later"
                                TapHandler { onTapped: Pins.move(chip.modelData, 1) }
                            }
                            Txt {
                                text: Theme.gClose; color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                                Accessible.name: "Unpin"
                                TapHandler { onTapped: Pins.set(chip.modelData, false) }
                            }
                        }
                    }
                }
                Txt { visible: Pins.current.length === 0; text: "Nothing is pinned: pick below."; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
            }

            Rectangle { width: parent.width; height: 1; color: Theme.lineDim }

            // every application, found by typing
            Rectangle {
                width: Math.min(parent.width, 320)
                height: 28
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
                    onTextChanged: root.query = text
                    Keys.onReturnPressed: if (root.found.length > 0) Pins.set(root.keyOf(root.found[0]), !root.pinned(root.found[0]))
                    Txt { anchors.fill: parent; verticalAlignment: Text.AlignVCenter; visible: finder.text === ""; text: "find an application to pin"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
                }
            }
            Flow {
                width: parent.width
                spacing: 6
                Repeater {
                    model: root.found
                    Rectangle {
                        id: tile
                        required property var modelData
                        readonly property bool on: root.pinned(modelData)
                        width: 92
                        height: 70
                        radius: Math.min(Theme.radius, 6)
                        color: tileMouse.containsMouse ? Theme.bgRaised : "transparent"
                        border.width: on ? 2 : 0
                        border.color: Theme.accent
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.name + (on ? ", pinned" : "")
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - 8
                            spacing: 4
                            AppIcon {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 30; height: 30
                                source: Icons.resolve(tile.modelData.icon, String(tile.modelData.id).replace(/\.desktop$/, ""))
                                fallbackText: tile.modelData.name
                            }
                            Txt {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                text: tile.modelData.name
                                font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                                color: tile.on ? Theme.accentInk : Theme.fg
                            }
                        }
                        MouseArea {
                            id: tileMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: Pins.set(root.keyOf(tile.modelData), !tile.on)
                        }
                    }
                }
            }
            Txt {
                visible: root.query.trim() === "" ? root.apps.length > 18 : root.found.length === 48
                text: root.query.trim() === "" ? (root.apps.length - 18) + " more: type to find one" : "the first 48: type to narrow it down"
                color: Theme.fgFaint
                font.pixelSize: Theme.fontSmall
            }
        }
    }
}
