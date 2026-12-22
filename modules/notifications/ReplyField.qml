// ReplyField.qml — the answer to a notice, written on its card (services/Notifs.qml, replies). The text is kept by the
// service, so a card made anew goes on where it was.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

ColumnLayout {
    id: root
    required property var notif
    readonly property bool sends: !!notif && notif.hasInlineReply      // else: its conversation is opened with the text
    readonly property int lineHeight: Math.ceil(metrics.height)
    spacing: 4

    FontMetrics { id: metrics; font: edit.font }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: Math.min(edit.implicitHeight, 5 * root.lineHeight) + 12
        color: Theme.bg
        radius: Math.min(Theme.radius, 6)
        border.width: 1
        border.color: edit.activeFocus && root.Window.active ? Theme.line : Theme.lineDim

        Flickable {
            id: flick
            anchors.left: parent.left; anchors.right: go.left; anchors.top: parent.top; anchors.bottom: parent.bottom
            anchors.margins: 6
            contentWidth: width
            contentHeight: edit.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            TextEdit {
                id: edit
                width: flick.width
                height: Math.max(implicitHeight, flick.height)
                color: Theme.fg
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
                wrapMode: TextEdit.Wrap
                textFormat: TextEdit.PlainText
                selectByMouse: true
                selectionColor: Theme.fg
                selectedTextColor: Theme.bg
                Accessible.name: "Reply"
                onTextChanged: Notifs.setDraft(root.notif, text)
                onCursorRectangleChanged: {
                    const r = cursorRectangle
                    if (r.y < flick.contentY) flick.contentY = r.y
                    else if (r.y + r.height > flick.contentY + flick.height) flick.contentY = r.y + r.height - flick.height
                }
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape) { Notifs.endReply(); event.accepted = true }
                    else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !(event.modifiers & Qt.ShiftModifier)) {
                        if (!event.isAutoRepeat) Notifs.sendReply(root.notif)
                        event.accepted = true
                    }
                }
                Component.onCompleted: {
                    text = Notifs.draftOf(root.notif)
                    cursorPosition = length
                    forceActiveFocus()
                }
                Txt {
                    visible: edit.length === 0
                    width: parent.width
                    text: root.notif ? (root.notif.inlineReplyPlaceholder || "Reply to " + root.notif.summary) : ""
                    color: Theme.fgFaint
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                }
            }
        }
        Btn {
            id: go
            anchors.right: parent.right; anchors.bottom: parent.bottom
            anchors.rightMargin: 3
            anchors.bottomMargin: Math.min(3, (root.lineHeight + 12 - height) / 2)      // beside a single line: level with it
            flat: true
            enabled: edit.text.trim() !== ""
            label: root.sends ? "SEND" : "OPEN"
            onClicked: Notifs.sendReply(root.notif)
        }
    }
    Txt {
        Layout.fillWidth: true
        text: root.sends ? "Enter sends · Shift+Enter new line · Esc closes" : "Enter opens the chat, you send it there"
        color: Theme.fgFaint
        font.pixelSize: 10
        elide: Text.ElideRight
    }
    // left empty and clicked away from: nobody is answering any more
    readonly property bool idle: !root.Window.active && edit.length === 0
    Timer { running: root.idle; interval: 4000; onTriggered: Notifs.endReply() }
}
