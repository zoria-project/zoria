// IdentStrip.qml — who is at this desktop, under CONTROL's title (Config.controlScan, GHOST): your picture as a scan
// (components/IdentScan.qml) and what the system knows of you. All of it is real: the account's name and login, the
// machine's name, how long it has been up.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Box {
    id: root
    color: Theme.bgAlt
    border.color: Theme.lineDim
    implicitHeight: scan.side + 2 * inset
    readonly property int inset: 10
    readonly property var facts: [["IDENT", Avatar.realName || Avatar.user]].concat(Avatar.facts)
    onVisibleChanged: if (visible) scan.scan()
    Component.onCompleted: scan.scan()

    RowLayout {
        anchors.fill: parent
        anchors.margins: root.inset
        spacing: 14
        IdentScan { id: scan; side: Theme.px(88); Layout.alignment: Qt.AlignTop }
        GridLayout {                                    // from the portrait's top to its bottom, every row as high as the next
            Layout.fillWidth: true
            Layout.preferredHeight: scan.side
            Layout.alignment: Qt.AlignTop
            columns: 2
            columnSpacing: 10
            rowSpacing: 0
            uniformCellHeights: true
            Repeater {
                model: root.facts.length * 2
                Txt {
                    required property int index
                    readonly property var fact: root.facts[Math.floor(index / 2)] || ["", ""]
                    Layout.fillWidth: index % 2 === 1
                    Layout.minimumWidth: index % 2 ? 0 : 52
                    Layout.fillHeight: true
                    verticalAlignment: Text.AlignVCenter
                    text: fact[index % 2]
                    textFormat: Text.PlainText
                    color: index % 2 ? Theme.fg : Theme.fgDim
                    font.pixelSize: Theme.fontSmall
                    font.bold: index === 1
                    elide: Text.ElideRight
                }
            }
            Txt {
                Layout.columnSpan: 2
                Layout.fillWidth: true
                visible: Avatar.status !== ""
                text: Avatar.status
                color: Theme.critical
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideRight
            }
        }
    }
}
