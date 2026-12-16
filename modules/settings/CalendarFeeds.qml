// Feed addresses may contain tokens. Only the server name and a short ID appear after adding.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Column {
    id: feeds
    spacing: 6
    function subscribe() {
        if (!link.text.trim() || Agenda.syncing) return
        Agenda.updateFeeds("add", link.text)
        link.clear()
    }
    Txt {
        text: "Read-only subscriptions · HTTPS / webcal"
        color: Theme.fgDim; font.pixelSize: Theme.fontSmall
        width: parent.width; wrapMode: Text.Wrap
    }
    RowLayout {
        width: parent.width
        Rectangle {
            Layout.fillWidth: true; implicitHeight: 30
            radius: Math.min(Theme.radius, 4)
            color: Theme.bg; border.color: link.activeFocus ? Theme.accent : Theme.lineDim
            Txt {
                anchors.fill: parent; anchors.leftMargin: 8
                visible: !link.text.length
                text: "Paste calendar link"; color: Theme.fgDim
                font.pixelSize: Theme.fontSmall; elide: Text.ElideRight
            }
            TextInput {
                id: link
                anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                verticalAlignment: Text.AlignVCenter
                clip: true; color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                echoMode: TextInput.Password
                Accessible.name: "Calendar subscription link"
                onAccepted: feeds.subscribe()
            }
        }
        Btn { label: "Subscribe"; enabled: !!link.text.trim() && !Agenda.syncing; onClicked: feeds.subscribe() }
    }
    Repeater {
        model: Agenda.feeds
        delegate: RowLayout {
            id: feedRow
            required property var modelData
            width: feeds.width
            ColumnLayout {
                Layout.fillWidth: true; spacing: 2
                Txt {
                    Layout.fillWidth: true; elide: Text.ElideMiddle
                    text: feedRow.modelData.host + " · " + feedRow.modelData.id.slice(0,6)
                    font.pixelSize: Theme.fontSmall
                }
                Txt {
                    Layout.fillWidth: true; elide: Text.ElideRight
                    text: (feedRow.modelData.failed ? "Offline copy · " : "Updated · ")
                        + Qt.formatDateTime(feedRow.modelData.time, "dd MMM HH:mm")
                    color: feedRow.modelData.failed ? Theme.critical : Theme.fgDim
                    font.pixelSize: Theme.fontSmall
                }
            }
            Btn {
                label: "Remove"; confirm: true; enabled: !Agenda.syncing
                onClicked: Agenda.updateFeeds("remove", feedRow.modelData.id)
            }
        }
    }
    Btn {
        visible: Agenda.syncing || Agenda.feeds.length > 0
        label: Agenda.syncing ? "Updating…" : "Sync now"
        enabled: !Agenda.syncing; onClicked: Agenda.syncNow()
    }
    Txt {
        visible: text !== ""; text: Agenda.syncError; color: Theme.critical
        width: parent.width; wrapMode: Text.Wrap; font.pixelSize: Theme.fontSmall
    }
}
