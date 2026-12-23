// KdeSchemeGallery.qml — every KDE colour scheme installed (the user's and the system's), each as a small window drawn in
// its own colours: the title bar, a sidebar, a list with a selected row, a button with the focus ring. A click lays the
// scheme over the shell as its palette (Themes.fromKdeScheme; zoria-helper palette --scheme maps the roles), and the push
// that follows takes it to GTK, Qt, the frames and the terminal like any colour pack. KDE's own choice is marked.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import qs.config
import qs.services
import qs.components

ColumnLayout {
    id: root
    spacing: 8
    property var schemes: []
    property string filter: ""
    property bool loading: false
    property int brief: 0                 // above 0: only so many until "Show all" or a filter; what follows on the page stays near
    property bool all: false
    readonly property bool cut: brief > 0 && !all && filter === "" && shown.length > brief
    readonly property var shown: schemes.filter(s => filter === "" || s.name.toLowerCase().indexOf(filter.toLowerCase()) >= 0)
    readonly property int cardW: 176
    readonly property int cardH: 116

    function refresh() {
        if (lister.running) return
        loading = true
        lister.running = true
    }
    onVisibleChanged: if (visible && schemes.length === 0) refresh()
    Component.onCompleted: if (visible) refresh()

    Process {
        id: lister
        command: [Quickshell.shellPath("bin/zoria-helper"), "palette", "--schemes"]
        stdout: StdioCollector {
            onStreamFinished: {
                try { root.schemes = JSON.parse(text) } catch (e) { root.schemes = [] }
                root.loading = false
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Txt {
            text: "KDE colour schemes"
            color: Theme.fgDim
            font.pixelSize: Theme.fontSmall
            font.bold: true
        }
        Txt {
            text: root.loading ? "reading…" : root.shown.length + (root.filter !== "" ? " of " + root.schemes.length : "")
            color: Theme.fgFaint
            font.pixelSize: Theme.fontSmall
        }
        Item { Layout.fillWidth: true }
        Rectangle {
            Layout.preferredWidth: 180
            implicitHeight: 24
            radius: Math.min(Theme.radius, 6)
            color: Theme.bgAlt
            border.width: 1
            border.color: search.activeFocus ? Theme.line : Theme.lineDim
            TextInput {
                id: search
                anchors.fill: parent
                anchors.margins: 5
                verticalAlignment: Text.AlignVCenter
                color: Theme.fg
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
                clip: true
                onTextChanged: root.filter = text
                Txt { visible: search.text === "" && !search.activeFocus; text: "filter"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall; anchors.verticalCenter: parent.verticalCenter }
            }
        }
        Btn { label: "RELOAD"; fontSize: 10; onClicked: root.refresh() }
    }

    Txt {
        Layout.fillWidth: true
        visible: !root.loading && root.schemes.length === 0
        text: "No KDE colour schemes found (they live in ~/.local/share/color-schemes and /usr/share/color-schemes)."
        color: Theme.fgFaint
        font.pixelSize: Theme.fontSmall
        wrapMode: Text.Wrap
    }

    Flow {
        Layout.fillWidth: true
        spacing: 10
        Repeater {
            model: root.cut ? root.shown.slice(0, root.brief) : root.shown
            Item {
                id: card
                required property var modelData
                readonly property var c: modelData.preview
                readonly property bool chosen: Themes.current === "KDE " + modelData.name.toUpperCase()
                width: root.cardW
                height: root.cardH + 20

                Rectangle {                                   // the picture of a window in this scheme
                    id: win
                    width: root.cardW
                    height: root.cardH
                    color: card.c.window
                    radius: 4
                    border.width: card.chosen ? 2 : 1
                    border.color: card.chosen ? Theme.accent : mouse.containsMouse ? Theme.line : Theme.lineDim
                    clip: true

                    Rectangle {                               // the title bar
                        x: 1; y: 1; width: parent.width - 2; height: 17
                        color: card.c.title
                        Row {
                            anchors.left: parent.left; anchors.leftMargin: 6; anchors.verticalCenter: parent.verticalCenter
                            spacing: 3
                            Repeater { model: 3; Rectangle { width: 6; height: 6; radius: 3; color: card.c.titleText; opacity: 0.55 } }
                        }
                        Text {
                            anchors.centerIn: parent
                            width: parent.width - 50
                            horizontalAlignment: Text.AlignHCenter
                            textFormat: Text.PlainText
                            text: card.modelData.name
                            color: card.c.titleText
                            font.family: Theme.font
                            font.pixelSize: 9
                            elide: Text.ElideRight
                        }
                    }
                    Column {                                  // the sidebar, in the window's own colours
                        x: 8; y: 26
                        spacing: 6
                        Repeater {
                            model: 4
                            Rectangle {
                                required property int index
                                width: index === 0 ? 30 : 26 - index * 3; height: 4; radius: 2
                                color: index === 0 ? card.c.windowText : card.c.windowDim
                            }
                        }
                    }
                    Rectangle {                               // the list: a row, the selected row, an alternate row, a link
                        x: 46; y: 24; width: parent.width - 54; height: 62
                        color: card.c.view
                        radius: 2
                        border.width: 1
                        border.color: Qt.tint(card.c.view, Qt.alpha(card.c.viewText, 0.15))
                        Column {
                            anchors.fill: parent
                            anchors.margins: 4
                            spacing: 3
                            Rectangle { width: parent.width; height: 11; color: "transparent"
                                Rectangle { y: 3; width: parent.width * 0.7; height: 4; radius: 2; color: card.c.viewText } }
                            Rectangle { width: parent.width; height: 11; radius: 2; color: card.c.selection
                                Rectangle { x: 3; y: 3; width: parent.width * 0.55; height: 4; radius: 2; color: card.c.selectionText } }
                            Rectangle { width: parent.width; height: 11; color: card.c.alt
                                Rectangle { y: 3; width: parent.width * 0.6; height: 4; radius: 2; color: card.c.viewDim } }
                            Rectangle { width: parent.width; height: 11; color: "transparent"
                                Rectangle { y: 3; width: parent.width * 0.4; height: 4; radius: 2; color: card.c.link } }
                        }
                    }
                    Row {                                     // the state colours, as three dots
                        x: 8; y: parent.height - 18
                        spacing: 4
                        Repeater { model: [card.c.negative, card.c.neutral, card.c.positive]
                            Rectangle { required property var modelData; width: 7; height: 7; radius: 3.5; color: modelData } }
                    }
                    Rectangle {                               // a button, with the focus ring round it
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 7
                        width: 40; height: 16; radius: 3
                        color: card.c.button
                        border.width: 1
                        border.color: card.c.focus
                        Text { anchors.centerIn: parent; text: "OK"; color: card.c.buttonText; font.family: Theme.font; font.pixelSize: 9 }
                    }
                }
                Txt {
                    anchors.top: win.bottom
                    anchors.topMargin: 3
                    width: parent.width
                    text: card.modelData.name + (card.modelData.current ? "  · KDE now" : "")
                    color: card.chosen ? Theme.accentInk : Theme.fgDim
                    font.pixelSize: 10
                    font.bold: card.chosen
                    elide: Text.ElideRight
                }
                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: Themes.fromKdeScheme(card.modelData.file, card.modelData.name)
                }
            }
        }
    }
    Btn { visible: root.cut || (root.brief > 0 && root.all); label: root.cut ? "Show all " + root.shown.length : "Show fewer"; onClicked: root.all = !root.all }
}
