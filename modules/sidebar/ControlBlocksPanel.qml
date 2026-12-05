// ControlBlocksPanel.qml — small editor and renderer for custom CONTROL cards.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

ColumnLayout {
    id: root
    spacing: 6

    Repeater {
        model: ControlBlocks.items
        Box {
            required property var modelData
            Layout.fillWidth: true
            implicitHeight: card.implicitHeight + 12
            color: Theme.bgAlt
            border.color: Theme.lineDim
            RowLayout {
                id: card
                anchors.fill: parent
                anchors.margins: 6
                spacing: 6
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Txt { text: modelData.title.toUpperCase(); font.bold: true; font.pixelSize: 10 }
                    Txt { Layout.fillWidth: true; text: modelData.body || modelData.command; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                }
                Btn { visible: !!modelData.command; label: "RUN"; fontSize: 9; onClicked: ControlBlocks.run(modelData) }
            }
        }
    }
}
