// QuickLookWindow.qml — the quick look's window (ROADMAP 29; services/QuickLook.qml): over everything, the file in the
// middle. Space or Escape closes it, Enter opens the file in its application, Left / Right turn a PDF's pages, P plays a
// video (it never starts by itself). A click outside closes it too.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: Qt.alpha("black", 0.55)
    visible: QuickLook.shown
    WlrLayershell.namespace: "zoria-quicklook"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: visible ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    readonly property var info: QuickLook.info
    readonly property string kind: QuickLook.kind
    property bool playing: false
    onVisibleChanged: { playing = false; if (visible) keys.forceActiveFocus() }
    Component.onCompleted: keys.forceActiveFocus()           // built already showing: no change of `visible` to hear of
    Connections { target: QuickLook; function onPathChanged() { root.playing = false } }

    MouseArea { anchors.fill: parent; onClicked: QuickLook.close() }

    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width - 120, 1100)
        height: Math.min(parent.height - 120, 760)
        color: Theme.bg
        border.width: 1; border.color: Theme.line
        radius: Math.min(Theme.radius, 12)
        MouseArea { anchors.fill: parent }                         // a click on the card is not a click outside

        Item {
            id: keys
            focus: true
            Keys.onPressed: ev => {
                if (ev.key === Qt.Key_Space || ev.key === Qt.Key_Escape) QuickLook.close()
                else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) QuickLook.openOutside()
                else if (ev.key === Qt.Key_Right || ev.key === Qt.Key_PageDown) QuickLook.turn(1)
                else if (ev.key === Qt.Key_Left || ev.key === Qt.Key_PageUp) QuickLook.turn(-1)
                else if (ev.key === Qt.Key_P && root.kind === "video") root.playing = !root.playing
                else return
                ev.accepted = true
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Txt { Layout.fillWidth: true; elide: Text.ElideMiddle; text: root.info.name || QuickLook.path.split("/").pop(); font.bold: true }
                Txt {
                    color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                    text: QuickLook.loading && !root.kind ? "…"
                        : root.kind === "folder" ? (root.info.size || 0) + " inside"
                        : [root.info.mime || "", QuickLook.sizeText(root.info.size || 0),
                           root.kind === "pdf" ? "page " + (root.info.page || 1) + " of " + (root.info.pages || 1) : "",
                           (root.kind === "video" || root.kind === "audio") && root.info.duration > 0 ? QuickLook.timeText(root.info.duration) : ""].filter(s => s !== "").join("  ·  ")
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                // a picture, a PDF's page, a video's frame
                Image {
                    anchors.fill: parent
                    visible: (root.kind === "image" || root.kind === "pdf" || (root.kind === "video" && !root.playing)) && !!root.info.preview
                    source: visible ? QuickLook.urlOf(root.info.preview) : ""
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: false
                    mipmap: true
                    sourceSize.width: 2200
                }
                Loader {                                           // the film itself, only once P was pressed
                    anchors.fill: parent
                    active: root.kind === "video" && root.playing
                    source: "QuickLookVideo.qml"
                    onLoaded: item.file = QuickLook.path
                }
                Flickable {
                    anchors.fill: parent
                    visible: root.kind === "text" || root.kind === "folder"
                    contentHeight: body.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    Text {
                        id: body
                        width: parent.width
                        text: root.info.text || (root.kind === "folder" ? "(empty)" : "")
                        color: Theme.fg
                        font.family: Theme.terminalFont
                        font.pixelSize: Theme.fontSmall
                        wrapMode: Text.WrapAnywhere
                        textFormat: Text.PlainText
                    }
                }
                Txt {
                    anchors.centerIn: parent
                    visible: root.kind === "other" || root.kind === "audio" || root.kind === "missing" || (root.kind === "video" && !root.info.preview && !root.playing)
                        || ((root.kind === "pdf") && !root.info.preview && !QuickLook.loading)
                    color: Theme.fgDim
                    horizontalAlignment: Text.AlignHCenter
                    text: root.kind === "missing" ? "This file is not there any more."
                        : root.kind === "audio" ? "A sound: " + QuickLook.timeText(root.info.duration || 0) + ". Enter opens it."
                        : root.kind === "pdf" ? "This page could not be drawn."
                        : "No preview for this kind of file.\nEnter opens it in its application."
                }
            }

            Txt {
                Layout.fillWidth: true
                color: Theme.fgFaint; font.pixelSize: Theme.fontSmall
                text: "Space or Esc closes  ·  Enter opens it" + (root.kind === "pdf" && (root.info.pages || 1) > 1 ? "  ·  ← → pages" : "") + (root.kind === "video" ? "  ·  P plays" : "")
            }
        }
    }
}
