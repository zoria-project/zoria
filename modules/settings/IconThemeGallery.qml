// IconThemeGallery.qml — every icon theme installed, each shown by its own pictures of a few things everyone knows (a
// folder, a browser, a terminal, the settings, the file manager, an editor), so a theme is picked by what it looks
// like and not by its name in a list. A click makes it the icon theme of the desktop and of the shell at once.
// A monochrome set is drawn in the surface's ink here, as the shell will draw it.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import Qt5Compat.GraphicalEffects
import qs.config
import qs.services
import qs.components

ColumnLayout {
    id: root
    spacing: 8
    property var themes: []
    property string filter: ""
    property bool loading: false
    property int brief: 0                 // above 0: only so many, the current one first, until "Show all" or a filter
    property bool all: false
    readonly property bool cut: brief > 0 && !all && filter === "" && shown.length > brief
    readonly property var firstOnes: shown.filter(t => t.theme === current).concat(shown.filter(t => t.theme !== current)).slice(0, brief)
    readonly property var names: ["folder", "firefox", "utilities-terminal", "preferences-system", "system-file-manager", "accessories-text-editor"]
    readonly property var shown: themes.filter(t => filter === "" || t.label.toLowerCase().indexOf(filter.toLowerCase()) >= 0)
    readonly property string current: Config.shellIconTheme !== "" ? Config.shellIconTheme : String(Settings.kde.iconTheme || "")
    readonly property int cardW: 176
    readonly property int cardH: 84

    function refresh() {
        if (lister.running) return
        loading = true
        lister.running = true
    }
    onVisibleChanged: if (visible && themes.length === 0) refresh()
    Component.onCompleted: if (visible) refresh()
    function choose(theme) {
        Settings.chooseIcons(theme)                                   // the desktop's theme, and the style back to "theme"
        if (Config.shellIconTheme !== "") Settings.chooseShellIcons("@kde")   // the shell follows the desktop again
        settle.restart()
    }
    Timer { id: settle; interval: 1200; onTriggered: { Config.iconRevision++; Settings.refreshMonochrome() } }

    Process {
        id: lister
        command: ["nice", "-n", "10", Quickshell.shellPath("bin/zoria-helper"), "icons", "samples"].concat(root.names)
        stdout: StdioCollector {
            onStreamFinished: {
                try { root.themes = JSON.parse(text) } catch (e) { root.themes = [] }
                root.loading = false
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Txt { text: "Icon themes"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
        Txt {
            text: root.loading ? "looking at what is installed…" : root.shown.length + (root.filter !== "" ? " of " + root.themes.length : "")
            color: Theme.fgFaint
            font.pixelSize: Theme.fontSmall
        }
        Item { Layout.fillWidth: true }
        Rectangle {
            Layout.preferredWidth: 180
            implicitHeight: 24
            radius: Math.min(Theme.radius, 6)
            color: Theme.bg
            border.width: 1
            border.color: finder.activeFocus ? Theme.accent : Theme.lineDim
            TextInput {
                id: finder
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                verticalAlignment: TextInput.AlignVCenter
                color: Theme.fg
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
                clip: true
                onTextChanged: root.filter = text
                Txt { anchors.fill: parent; verticalAlignment: Text.AlignVCenter; visible: finder.text === ""; text: "filter"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall }
            }
        }
        Btn { label: "Reload"; onClicked: root.refresh() }
        // more of them: the community catalogue's page of whole icon themes (checked 2026-12-10), and the folder a
        // downloaded one is unpacked into (then Reload)
        Btn { label: root.browsing ? "Close the catalogue" : "Find more…"; active: root.browsing; onClicked: root.browsing = !root.browsing }
        Btn { label: "Icons folder"; onClicked: Quickshell.execDetached(["sh", "-c", "mkdir -p \"$1\" && exec sh \"$2\" \"$1\"", "sh", (Quickshell.env("XDG_DATA_HOME") || Quickshell.env("HOME") + "/.local/share") + "/icons", Quickshell.shellPath("scripts/open-folder.sh")]) }
    }

    // the catalogue, looked through and installed from here (opened by "Find more…")
    property bool browsing: Quickshell.env("ZORIA_CATALOGUE_OPEN") === "1"      // (the tests open it without a click)
    Loader {
        Layout.fillWidth: true
        active: root.browsing
        visible: active
        sourceComponent: CatalogueBrowser { kind: "icons"; onInstalled: root.refresh() }
    }
    Flow {
        Layout.fillWidth: true
        spacing: 10
        Repeater {
            model: root.cut ? root.firstOnes : root.shown
            Rectangle {
                id: card
                required property var modelData
                readonly property bool current: modelData.theme === root.current
                width: root.cardW
                height: root.cardH
                radius: Math.min(Theme.radius, 8)
                color: cardMouse.containsMouse ? Theme.bgRaised : Theme.bgAlt
                border.width: current ? 2 : 1
                border.color: current ? Theme.accent : Theme.lineDim
                Accessible.role: Accessible.Button
                Accessible.name: modelData.label + (current ? ", in use" : "")

                Column {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 8
                    Row {
                        spacing: 6
                        Repeater {
                            model: card.modelData.icons
                            Item {
                                required property string modelData
                                width: 21; height: 21
                                Image {                                 // the theme's own file, never another theme's stand-in
                                    id: sample
                                    anchors.fill: parent
                                    visible: parent.modelData !== "" && !card.modelData.mono
                                    source: parent.modelData !== "" ? "file://" + parent.modelData : ""
                                    sourceSize.width: 42; sourceSize.height: 42
                                    fillMode: Image.PreserveAspectFit
                                    asynchronous: true
                                }
                                ColorOverlay {                          // a monochrome set: in the surface's ink, as the shell draws it
                                    anchors.fill: sample
                                    source: sample
                                    color: Theme.fg
                                    visible: parent.modelData !== "" && card.modelData.mono
                                }
                                Rectangle { anchors.centerIn: parent; visible: parent.modelData === ""; width: 4; height: 4; radius: 2; color: Theme.lineDim }
                            }
                        }
                    }
                    Txt {
                        width: parent.width
                        elide: Text.ElideRight
                        text: card.modelData.label
                        font.pixelSize: Theme.fontSmall
                        font.bold: card.current
                    }
                    Txt {
                        width: parent.width
                        text: card.current ? "in use" : card.modelData.mono ? "monochrome" : ""
                        color: card.current ? Theme.accentInk : Theme.fgFaint
                        font.pixelSize: Math.max(9, Theme.fontSmall - 2)
                    }
                }
                MouseArea {
                    id: cardMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.choose(card.modelData.theme)
                }
            }
        }
    }
    Txt {
        Layout.fillWidth: true
        visible: Settings.iconStatus !== ""
        text: Settings.iconStatus
        color: Theme.fgDim
        font.pixelSize: Theme.fontSmall
    }
    Btn { visible: root.cut || (root.brief > 0 && root.all); label: root.cut ? "Show all " + root.shown.length : "Show fewer"; onClicked: root.all = !root.all }
}
