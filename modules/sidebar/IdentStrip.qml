// IdentStrip.qml — who is at this desktop, under CONTROL's title (Config.controlScan, GHOST): your picture as a scan
// (components/IdentScan.qml) and what the system knows of you. All of it is real: the account's name and login, the
// machine's name, how long it has been up.
import QtQuick
import QtQuick.Layouts
import Quickshell.Io
import qs.config
import qs.services
import qs.components

Box {
    id: root
    color: Theme.bgAlt
    border.color: Theme.lineDim
    implicitHeight: scan.side + 20
    readonly property var facts: [["IDENT", Avatar.realName || Avatar.user], ["LOGIN", Avatar.user], ["HOST", host.text().trim()],
        ["UP", SysMon.uptime > 0 ? SysMon.fmtUptime(SysMon.uptime) : ""]].filter(f => f[1] !== "")
    onVisibleChanged: if (visible) scan.scan()
    Component.onCompleted: scan.scan()

    FileView { id: host; path: "/proc/sys/kernel/hostname"; blockLoading: true; printErrors: false }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 16
        IdentScan { id: scan; side: Theme.px(84) }
        GridLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            columns: 2
            columnSpacing: 10
            rowSpacing: 4
            Repeater {
                model: root.facts.length * 2
                Txt {
                    required property int index
                    readonly property var fact: root.facts[Math.floor(index / 2)] || ["", ""]
                    Layout.fillWidth: index % 2 === 1
                    Layout.minimumWidth: index % 2 ? 0 : 52
                    text: fact[index % 2]
                    textFormat: Text.PlainText
                    color: index % 2 ? Theme.fg : Theme.fgDim
                    font.pixelSize: index === 1 ? Theme.fontNormal : Theme.fontSmall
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
