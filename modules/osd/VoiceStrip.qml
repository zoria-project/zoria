// VoiceStrip.qml — the strip at the bottom while you speak (services/Voice.qml): that it listens, how loud, and which window the
// words go to; then that they are being written down, or why there are none.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]
    anchors.bottom: true
    margins.bottom: Config.dockIconSize + 70
    exclusionMode: ExclusionMode.Ignore
    implicitWidth: Math.ceil(plate.width) + 32
    implicitHeight: plate.height + 32
    color: "transparent"
    visible: rev.shown
    WlrLayershell.namespace: "zoria-voice"
    WlrLayershell.layer: WlrLayer.Overlay
    // the key held: the window keeps the keyboard, nothing in it closes. Listening with the key up: Esc and Enter are the strip's.
    WlrLayershell.keyboardFocus: Voice.latched && !Voice.forLauncher ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    mask: Region { item: plate }
    Reveal { id: rev; open: Voice.phase !== ""; edge: "bottom"; distance: 14 }

    readonly property bool hears: Voice.phase === "listening"
    readonly property bool bad: Voice.phase === "trouble"
    property string words: ""                  // stays while the strip sinks away
    Connections { target: Voice; function onPhaseChanged() { root.say() } }
    Component.onCompleted: say()
    function say() { if (Voice.phase !== "") words = hears ? "into " + Voice.into : bad ? Voice.trouble : "writing it down" }

    Rectangle {
        id: plate
        x: 16; y: 16
        width: Math.min(2 * Math.ceil(row.implicitWidth / 2) + 28, (root.screen ? root.screen.width : 1280) - 64)          // whole pixels
        height: Theme.tonal ? 44 : 38
        opacity: rev.progress
        transform: Translate { y: rev.dy }
        color: Theme.tonal ? Theme.glassOverlay : Theme.bg
        border.width: 1
        border.color: root.hears ? Theme.critical : root.bad ? Theme.amber : Theme.line
        radius: Theme.tonal ? Theme.soft(height / 2) : Math.min(Theme.radius, 8)
        focus: true
        Keys.onPressed: ev => {
            if (ev.key === Qt.Key_Escape) Voice.drop()
            else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) Voice.finish()
            ev.accepted = true
        }
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 12
            height: parent.height
            Txt { text: Theme.gMic; height: parent.height; verticalAlignment: Text.AlignVCenter; font.pixelSize: Theme.fontLarge
                  color: root.hears ? Theme.critical : root.bad ? Theme.amber : Theme.fg }
            Row {
                visible: root.hears
                spacing: 2
                height: parent.height
                Repeater {
                    model: 24
                    Rectangle {
                        required property int index
                        readonly property int at: index - (24 - Voice.levels.length)
                        anchors.verticalCenter: parent.verticalCenter
                        width: 3
                        height: 2 + 18 * (at >= 0 ? Voice.levels[at] : 0)
                        color: Theme.fg
                    }
                }
            }
            Txt { text: root.words; height: parent.height; verticalAlignment: Text.AlignVCenter; color: Theme.fg; elide: Text.ElideRight
                  width: Math.min(implicitWidth, 420) }
            Txt { visible: root.hears; height: parent.height; verticalAlignment: Text.AlignVCenter; color: Theme.fgDim
                  text: Math.floor(Voice.seconds / 60) + ":" + String(Voice.seconds % 60).padStart(2, "0") }
            Txt { visible: root.hears && Voice.latched; height: parent.height; verticalAlignment: Text.AlignVCenter; color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                  text: "enter: write it down   esc: throw it away" }
        }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: if (root.hears) Voice.finish(); else if (root.bad) Voice.drop() }
    }
}
