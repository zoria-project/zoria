// RailChip.qml — what a chip looks like on a side bar (Chip.qml with `rail`; the bar says how wide the rail is, Bar.qml):
//   an indicator    its picture alone, one cell of the grid; what has no picture (the keyboard's layout) is its letters
//   a load          narrow: its picture over a short line that fills; wide: picture, line and number in one row
//   what passes     (a timer, a download, a recording) narrow: picture over its value; wide: picture, name and value
import QtQuick
import qs.config

Item {
    id: root
    property var chip: null
    property var rail: null
    readonly property bool wide: !!rail && rail.wide
    readonly property bool load: !!chip && chip.level >= 0
    readonly property bool whole: load || (!!chip && chip.passing)
    readonly property color ink: !chip ? Theme.barInk : chip.alert ? Theme.critical : chip.active ? (chip.tonal ? Theme.accent : chip.glassTray ? Theme.barInk : Theme.onAccent) : Theme.barInk
    readonly property color dim: !chip || chip.alert || chip.active ? ink : Theme.aeroBar ? Theme.barInk : Theme.barDim
    readonly property string sign: !chip ? "" : chip.railGlyph !== "" ? chip.railGlyph : chip.glyph
    component Said: Text {
        textFormat: Text.PlainText
        font.family: Theme.font
        font.features: ({ "tnum": 1 })
        elide: Text.ElideRight
    }

    Said {                                             // one cell
        visible: !root.whole
        anchors.centerIn: parent
        text: root.sign !== "" ? root.sign : root.chip ? root.chip.value : ""
        color: root.ink
        font.pixelSize: root.sign !== "" ? Theme.fontNormal + 4 : Theme.fontSmall
        font.bold: root.sign === ""
    }
    Column {                                           // narrow, across the whole rail
        visible: root.whole && !root.wide
        anchors.centerIn: parent
        spacing: 4
        Said { anchors.horizontalCenter: parent.horizontalCenter; text: root.sign; color: root.load ? root.dim : root.ink; font.pixelSize: Theme.fontNormal + 2 }
        Rectangle {
            visible: root.load
            width: Math.min(30, root.width - 8); height: 3; color: Theme.alpha(Theme.barInk, 0.22)
            Rectangle { height: parent.height; width: Math.round(parent.width * Math.max(0, Math.min(1, root.chip ? root.chip.level : 0))); color: root.ink }
        }
        Said { visible: !root.load; anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(implicitWidth, root.width); text: root.chip ? root.chip.value : ""; color: root.ink; font.pixelSize: Math.max(8, Theme.fontSmall - 2); font.bold: true }
    }
    Item {                                             // wide
        visible: root.whole && root.wide
        anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
        Said { id: wideSign; width: 20; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter; text: root.sign; color: root.dim; font.pixelSize: Theme.fontNormal + 2 }
        Rectangle {
            visible: root.load
            anchors.left: wideSign.right; anchors.leftMargin: 9; anchors.right: number.left; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
            height: 3; color: Theme.alpha(Theme.barInk, 0.22)
            Rectangle { height: parent.height; width: Math.round(parent.width * Math.max(0, Math.min(1, root.chip ? root.chip.level : 0))); color: root.ink }
        }
        Said { visible: !root.load; anchors.left: wideSign.right; anchors.leftMargin: 9; anchors.right: number.left; anchors.verticalCenter: parent.verticalCenter; text: root.chip ? root.chip.railName : ""; color: root.dim; font.pixelSize: Theme.fontNormal }
        Said {
            id: number
            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
            width: root.load ? 44 : implicitWidth; horizontalAlignment: Text.AlignRight
            text: root.chip ? root.chip.value : ""; color: root.ink; font.pixelSize: Theme.fontNormal; font.bold: true
        }
    }
}
