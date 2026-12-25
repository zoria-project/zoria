// AdminTable.qml — object table of the current category (column widths in characters).
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Item {
    id: root
    signal activated()

    TextMetrics { id: cw; font.family: Theme.font; font.pixelSize: Theme.fontSmall; text: "M" }
    readonly property real charW: cw.advanceWidth
    readonly property var cols: Admin.columns
    readonly property real fixedW: cols.reduce((sum, c) => sum + (c.w > 0 ? c.w * charW + 12 : 0), 0)

    function colWidth(c) { return c.w > 0 ? c.w * charW + 12 : Math.max(80, root.width - fixedW - 20) }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // header
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 24
            color: Theme.bgRaised
            Row {
                anchors.fill: parent
                anchors.leftMargin: 8
                Repeater {
                    model: root.cols
                    Txt {
                        required property var modelData
                        width: root.colWidth(modelData)
                        height: 24
                        text: modelData.t
                        color: Theme.fgDim
                        font.pixelSize: Theme.fontSmall
                        font.bold: true
                    }
                }
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: Admin.filtered
            currentIndex: Admin.rowIndex
            highlightMoveDuration: 0
            boundsBehavior: Flickable.StopAtBounds
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

            delegate: Rectangle {
                id: rowItem
                required property var modelData
                required property int index
                readonly property bool sel: index === Admin.rowIndex
                width: ListView.view.width
                height: 22
                radius: Math.min(Theme.hl, 6)
                color: sel ? Theme.accent : (rowMouse.containsMouse ? Theme.bgRaised : (index % 2 ? Theme.bgAlt : "transparent"))

                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    Repeater {
                        model: rowItem.modelData.cells
                        Txt {
                            required property var modelData
                            required property int index
                            width: root.colWidth(root.cols[index] || { w: 0 })
                            height: 22
                            text: modelData
                            elide: Text.ElideRight
                            font.pixelSize: Theme.fontSmall
                            color: rowItem.sel ? Theme.onAccent
                                : (rowItem.modelData.alert ? Theme.critical : (index === 0 ? Theme.fg : Theme.fgDim))
                            font.bold: rowItem.sel
                        }
                    }
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: Admin.rowIndex = rowItem.index
                    onDoubleClicked: { Admin.rowIndex = rowItem.index; root.activated() }
                }
            }

            Txt {
                anchors.centerIn: parent
                width: parent.width - 40
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: list.count === 0
                text: Admin.loading ? "loading…" : (Admin.hint !== "" ? Admin.hint : "-- no data --")
                color: Theme.fgFaint
            }
        }
    }
}
