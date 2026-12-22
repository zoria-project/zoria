// AlertChip.qml — the critical warnings' module in the bar (services/Alerts.qml; the user's pick "C"): filled red while a
// warning waits for an answer, a red outline once every one is acknowledged (for ten minutes), gone when none holds. The most urgent one's
// short text and how many more; a click shows every card, acknowledged ones too.
import QtQuick
import qs.config
import qs.services

Item {
    id: root
    readonly property var list: Alerts.inBar       // an acknowledged one leaves after Alerts.quietAfter
    readonly property bool waiting: Alerts.pending.length > 0
    readonly property color ink: {
        const c = Qt.color(Theme.critical)
        return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b > 0.4 ? Theme.bg : "#ffffff"
    }
    visible: list.length > 0
    implicitHeight: Theme.tonal ? 32 : 30
    implicitWidth: visible ? row.implicitWidth + 18 : 0

    Rectangle {
        anchors.centerIn: parent
        width: parent.width
        height: Math.min(parent.height - 6, 26)
        radius: Theme.tonal ? height / 2 : Config.barStyle === "plasma" ? Theme.radius : Math.min(4, Theme.radius)
        color: root.waiting ? Theme.critical : (mouse.containsMouse ? Theme.criticalSoft : "transparent")
        border.width: root.waiting ? 0 : 1
        border.color: Theme.critical
    }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 5
        Text {
            visible: Config.barLabelStyle !== "text"
            text: Theme.g(0xF0026)
            color: root.waiting ? root.ink : Theme.critical
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall + 2
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
            textFormat: Text.PlainText
            text: root.list.length === 0 ? "" : root.list[0].short + (root.list.length > 1 ? "  +" + (root.list.length - 1) : "")
            color: root.waiting ? root.ink : Theme.critical
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
            font.bold: true
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: Alerts.panelOpen = !Alerts.panelOpen
    }
}
