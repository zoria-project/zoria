// ReceiptCard.qml — what is left of a reply, where its notice stood: the text, and what became of it (services/Notifs.qml).
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Box {
    id: root
    required property var receipt
    readonly property string mode: receipt ? receipt.mode : ""
    readonly property string app: receipt && receipt.appName ? receipt.appName : "the application"
    readonly property bool held: mode === "copied" || mode === "lost"       // it needs its writer still
    color: Theme.glassOverlay
    border.color: mode === "lost" ? Theme.critical : Theme.tonal ? Theme.alpha(Theme.fg, 0.08) : Theme.line
    implicitHeight: layout.implicitHeight + 2 * Theme.pad

    HoverHandler { id: over }
    // a text that was not sent stays until it is closed
    Timer { running: root.mode !== "lost" && root.mode !== "opening" && !over.hovered; interval: root.mode === "copied" ? 9000 : 2600; onTriggered: Notifs.dropReceipt(root.receipt) }

    ColumnLayout {
        id: layout
        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
        anchors.margins: Theme.pad
        spacing: 6
        RowLayout {
            Layout.fillWidth: true
            Txt {
                Layout.fillWidth: true
                text: Theme.tag(root.app)
                color: Theme.fgDim
                font.pixelSize: Theme.fontSmall
                font.bold: true
                elide: Text.ElideRight
            }
            Txt {
                text: Theme.gClose
                color: close.containsMouse ? Theme.fg : Theme.fgDim
                font.pixelSize: 14
                MouseArea { id: close; anchors.fill: parent; anchors.margins: -4; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Notifs.dropReceipt(root.receipt) }
            }
        }
        Txt { Layout.fillWidth: true; text: root.receipt ? root.receipt.who : ""; font.bold: true; elide: Text.ElideRight }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Rectangle { Layout.fillHeight: true; implicitWidth: 2; color: root.mode === "lost" ? Theme.critical : Theme.fg }
            Text {
                Layout.fillWidth: true
                text: root.receipt ? root.receipt.text : ""
                textFormat: Text.PlainText
                color: Theme.fg
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
                wrapMode: Text.Wrap
                maximumLineCount: root.mode === "lost" ? 12 : 4
                elide: Text.ElideRight
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Txt {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: root.mode === "sent" ? "Sent"
                    : root.mode === "opening" ? "Opening the chat…"
                    : root.mode === "opened" ? "In the chat · send it there"
                    : root.mode === "copied" ? "Copied · paste it in the chat with Ctrl+V"
                    : root.app + " took this notification back. Not sent."
                color: root.mode === "lost" ? Theme.critical : Theme.fgDim
                font.pixelSize: 10
            }
            Btn {
                visible: root.held
                flat: true
                fontSize: 10
                label: "COPY"
                onClicked: { Clipboard.setText(root.receipt.text); Notifs.dropReceipt(root.receipt) }
            }
        }
    }
}
