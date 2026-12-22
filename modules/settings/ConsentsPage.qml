// ConsentsPage.qml — Settings → System → Permissions: what each app was allowed or denied once and for all, and Remove,
// after which the system asks again (services/Consents.qml). A "no" is listed too: it is kept as firmly as a "yes".
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Column {
    id: root
    spacing: 10
    onVisibleChanged: if (visible) Consents.refresh()
    Component.onCompleted: if (visible) Consents.refresh()

    Txt {
        width: parent.width
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
        color: Theme.fgDim
        text: "The system asks once and keeps the answer, a no as well as a yes. Remove one, and it asks again the next time the app wants to."
    }
    Txt {
        width: parent.width
        visible: Consents.status !== ""
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontSmall
        color: Theme.critical
        text: Consents.status
    }
    Txt {
        width: parent.width
        visible: Consents.loaded && Consents.list.length === 0
        color: Theme.fgDim
        text: "No app has asked yet."
    }

    Rectangle {
        width: root.width
        visible: Consents.list.length > 0
        implicitHeight: list.implicitHeight
        radius: Theme.radius
        color: Theme.bgAlt
        border.width: 1
        border.color: Theme.lineDim

        Column {
            id: list
            width: parent.width
            Repeater {
                model: Consents.sorted
                Item {
                    id: row
                    required property var modelData
                    required property int index
                    width: list.width
                    height: 46
                    Rectangle { visible: row.index > 0; width: parent.width - 24; x: 12; height: 1; color: Theme.lineDim }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14; anchors.rightMargin: 10
                        spacing: 10
                        AppIcon {
                            Layout.preferredWidth: 22
                            Layout.preferredHeight: 22
                            source: Icons.resolve(Consents.iconOf(row.modelData.app), row.modelData.app)
                            fallbackText: Consents.nameOf(row.modelData.app)
                        }
                        Column {
                            Layout.fillWidth: true
                            Txt { width: parent.width; elide: Text.ElideRight; textFormat: Text.PlainText; text: Consents.nameOf(row.modelData.app); font.pixelSize: Theme.fontNormal }
                            Txt { width: parent.width; elide: Text.ElideRight; text: Consents.words[row.modelData.id] || row.modelData.id; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                        }
                        Txt { text: row.modelData.allowed ? "allowed" : "denied"; color: row.modelData.allowed ? Theme.fg : Theme.fgDim; font.pixelSize: Theme.fontSmall }
                        Btn { label: "Remove"; quiet: true; onClicked: Consents.remove(row.modelData) }
                    }
                }
            }
        }
    }
}
