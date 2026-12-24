import QtQuick
import qs.config
import qs.services
import qs.components
import "../../components/arcana.js" as Arcana

Item {
    id: root
    readonly property int groupSize: Math.max(1, Config.workspaceGroupSize || KWin.count)
    property var rail: null                      // on a side bar (Bar.qml `rail`): narrow, squares one under another; wide, in rows across it
    readonly property int across: rail ? (rail.wide ? Math.min(5, Math.max(1, KWin.count)) : 1) : 0
    property bool vertical: false               // on a side bar (ROADMAP 7.2) the workspaces stand in a column
    readonly property real availableHeight: Math.max(12, vertical ? Config.barHeight - 4 : parent ? parent.height - 4 : Config.barHeight - 4)
    readonly property int columns: rail ? across : Config.workspaceColumns || (groupSize === 4 ? 2 : groupSize)
    readonly property int rows: Math.max(1, Math.ceil(Math.min(groupSize, KWin.count) / columns))
    readonly property int cell: rail ? Theme.px(28) : Math.max(8, Math.floor(Math.min(Config.workspaceCellSize || 1000,
        (availableHeight - (rows - 1) * Config.workspaceGap) / rows)))
    readonly property int cellWidth: rail && rail.wide ? Math.floor((rail.room - 4 - (across - 1) * Config.workspaceGap) / across) : cell
    readonly property var names: Config.workspaceGroupNames.split(",")
    readonly property var workspaceNames: Config.workspaceNames.split(",")
    implicitWidth: Config.workspacePills ? pills.implicitWidth : groups.implicitWidth
    implicitHeight: Config.workspacePills ? pills.implicitHeight : groups.implicitHeight

    // Pills (STANDARD): every workspace a small round mark with its number, the current one a wide pill in the accent.
    // The number stays: it is the key that takes you there (Super+number).
    Grid {
        id: pills
        visible: Config.workspacePills
        anchors.centerIn: parent
        columns: root.rail ? root.across : root.vertical ? 1 : Math.max(1, KWin.count)
        horizontalItemAlignment: Grid.AlignHCenter
        spacing: 4
        Repeater {
            model: Config.workspacePills ? KWin.count : 0
            Rectangle {
                id: pill
                required property int index
                readonly property int number: index + 1
                readonly property bool isCurrent: number === KWin.current
                height: Theme.px(22)
                width: Config.arcana ? Math.max(Theme.px(24), mark.implicitWidth + 14) : isCurrent ? Theme.px(34) : Theme.px(22)
                radius: Config.arcana ? 3 : height / 2
                color: isCurrent ? (Config.arcana ? Theme.alpha(Theme.accent, 0.32) : Theme.accent) : pillMouse.pressed ? Theme.pressLayer : pillMouse.containsMouse ? Theme.alpha(Theme.fg, 0.12) : Config.arcana ? "transparent" : Theme.alpha(Theme.fg, 0.05)
                border.width: Config.checkerTrim || (Config.arcana && isCurrent) ? 1 : 0
                border.color: Config.arcana ? Theme.accent : isCurrent ? Theme.amber : Qt.alpha(Theme.amber, 0.28)
                Behavior on width { NumberAnimation { duration: Config.reducedMotion ? 0 : 180; easing.type: Easing.OutCubic } }
                Behavior on color { ColorAnimation { duration: 140 } }
                Text {
                    id: mark
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: Config.arcana ? Arcana.roman(pill.number) : Config.workspaceHeart && pill.isCurrent ? "\u2665" : pill.number
                    color: pill.isCurrent ? (Config.arcana ? Theme.fg : Theme.onAccent) : pillMouse.containsMouse ? Theme.fg : Theme.fgDim
                    font.family: Config.arcana ? Theme.fontDisplay : Theme.font
                    font.pixelSize: Theme.fontSmall + (Config.arcana ? 3 : 0)
                    font.weight: Config.arcana ? Font.Normal : pill.isCurrent ? Font.Bold : Font.Medium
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
    Grid {
        id: groups
        visible: !Config.workspacePills
        anchors.centerIn: parent
        columns: root.vertical ? 1 : Math.max(1, Math.ceil(KWin.count / root.groupSize))
        horizontalItemAlignment: Grid.AlignHCenter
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
                    visible: Config.workspaceGroupSize > 0 && text !== "" && !root.rail
                    textFormat: Text.PlainText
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
                                textFormat: Text.PlainText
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
