import QtQuick
import qs.config
import qs.services
import qs.components

Item {
    id: root
    readonly property int groupSize: Config.workspaceGroupSize || KWin.count
    readonly property real availableHeight: Math.max(12, parent ? parent.height - 4 : Config.barHeight - 4)
    readonly property int columns: Config.workspaceColumns || (groupSize === 4 ? 2 : groupSize)
    readonly property int rows: Math.ceil(Math.min(groupSize, KWin.count) / columns)
    readonly property int cell: Math.max(8, Math.floor(Math.min(Config.workspaceCellSize || 1000,
        (availableHeight - (rows - 1) * Config.workspaceGap) / rows)))
    readonly property int cellWidth: cell
    readonly property var names: Config.workspaceGroupNames.split(",")
    readonly property var workspaceNames: Config.workspaceNames.split(",")
    implicitWidth: Config.workspacePills ? pills.implicitWidth : groups.implicitWidth
    implicitHeight: Config.workspacePills ? pills.implicitHeight : groups.implicitHeight

    // Pills (STANDARD): every workspace a small round mark with its number, the current one a wide pill in the accent.
    // The number stays: it is the key that takes you there (Super+number).
    Row {
        id: pills
        visible: Config.workspacePills
        anchors.centerIn: parent
        spacing: 4
        Repeater {
            model: Config.workspacePills ? KWin.count : 0
            Rectangle {
                id: pill
                required property int index
                readonly property int number: index + 1
                readonly property bool isCurrent: number === KWin.current
                readonly property string suit: ["\u2660", "\u2665", "\u2666", "\u2663"][index % 4]
                readonly property string wsLabel: (root.workspaceNames[index] || "").trim()
                height: Theme.px(22)
                width: isCurrent ? Math.max(Theme.px(36), pillText.implicitWidth + 18) : Math.max(Theme.px(22), pillText.implicitWidth + 12)
                radius: height / 2
                color: isCurrent ? Theme.accent : pillMouse.pressed ? Theme.pressLayer : pillMouse.containsMouse ? Theme.alpha(Theme.fg, 0.12) : Theme.alpha(Theme.fg, 0.05)
                border.width: Config.checkerTrim ? 1 : 0
                border.color: isCurrent ? Theme.amber : Qt.alpha(Theme.amber, 0.30)
                Behavior on width { NumberAnimation { duration: Config.reducedMotion ? 0 : 180; easing.type: Easing.OutCubic } }
                Behavior on color { ColorAnimation { duration: 140 } }
                Text {
                    id: pillText
                    anchors.centerIn: parent
                    text: Config.checkerTrim
                        ? (pill.isCurrent && pill.wsLabel !== "" ? pill.suit + " " + pill.wsLabel : pill.suit + " " + pill.number)
                        : pill.number
                    color: pill.isCurrent ? Theme.onAccent : pillMouse.containsMouse ? Theme.fg : (Config.checkerTrim && (pill.index % 4 === 1 || pill.index % 4 === 2) ? Theme.critical : Theme.fgDim)
                    font.family: Config.checkerTrim ? Theme.fontDisplay : Theme.font
                    font.pixelSize: Theme.fontSmall
                    font.weight: pill.isCurrent ? Font.Bold : Font.Medium
                }
                MouseArea {
                    id: pillMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: KWin.switchTo(pill.number)
                }
            }
        }
    }
    Row {
        id: groups
        visible: !Config.workspacePills
        anchors.centerIn: parent
        spacing: Config.workspaceGap + (Config.workspaceGroupSize > 0 ? 6 : 0)
        Repeater {
            model: Math.ceil(KWin.count / root.groupSize)
            Row {
                id: group
                required property int index
                readonly property int start: index * root.groupSize
                readonly property int count: Math.min(root.groupSize, KWin.count - start)
                spacing: 4
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: Config.workspaceGroupSize > 0 && text !== ""
                    text: (root.names[group.index] || "").trim()
                    color: Theme.fgDim
                    font.family: Theme.font
                    font.pixelSize: Math.max(8, Math.floor(root.cell * 0.36))
                }
                Grid {
                    columns: root.columns
                    spacing: Config.workspaceGap
                    Repeater {
                        model: group.count
                        Rectangle {
                            id: cellItem
                            required property int index
                            readonly property int number: group.start + index + 1
                            readonly property bool isCurrent: number === KWin.current
                            width: root.cellWidth
                            height: root.cell
                            radius: Math.min(Config.workspaceRadius, width / 2)
                            color: isCurrent ? Theme.accent : mouse.containsMouse ? Theme.bgRaised : "transparent"
                            border.width: Config.workspaceBorder
                            border.color: isCurrent ? Theme.accent : Theme.fgDim
                            Text {
                                anchors.centerIn: parent
                                text: cellItem.number
                                color: cellItem.isCurrent ? Theme.onAccent : Theme.fgDim
                                font.family: Theme.font
                                font.pixelSize: Math.max(7, Math.floor(root.cell * 0.44))
                            }
                            MouseArea {
                                id: mouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: KWin.switchTo(cellItem.number)
                            }
                        }
                    }
                }
            }
        }
    }
    WheelHandler {
        onWheel: ev => {
            const n = KWin.current + (ev.angleDelta.y < 0 ? 1 : -1)
            if (n >= 1 && n <= KWin.count) KWin.switchTo(n)
        }
    }
}
