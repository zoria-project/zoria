// Screensaver.qml — after a while without input the screens go dark and something small moves on them: the time
// drifting slowly, a field of stars, or a word bouncing off the edges. Any key, click or real pointer movement ends it.
// It is a picture, not a lock: locking after idle is the idle service's job (swayidle / the session's own).
// Started by Ui.screensaver: the idle timer in services/Ui.qml (Config.screensaverMinutes), `>screensaver`, or a key.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services

Variants {
    model: Ui.screensaver ? Quickshell.screens : []
    PanelWindow {
        id: root
        required property var modelData
        screen: modelData
        anchors { top: true; bottom: true; left: true; right: true }
        exclusionMode: ExclusionMode.Ignore
        color: "#000000"
        WlrLayershell.namespace: "zoria-screensaver"
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.keyboardFocus: WlrKeyboardFocus.Exclusive

        readonly property string style: Config.screensaverStyle
        readonly property color ink: Qt.lighter(Theme.accent.hslLightness < 0.25 ? Theme.fg : Theme.accent, 1.0)
        property real startX: -1
        property real startY: -1
        function end() { Ui.screensaver = false }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            cursorShape: Qt.BlankCursor
            onPressed: root.end()
            onWheel: root.end()
            // the pointer "moves" when the surface appears under it: only a real movement counts
            onPositionChanged: ev => {
                if (root.startX < 0) { root.startX = ev.x; root.startY = ev.y; return }
                if (Math.abs(ev.x - root.startX) + Math.abs(ev.y - root.startY) > 12) root.end()
            }
        }
        FocusScope {
            anchors.fill: parent
            focus: true
            Component.onCompleted: forceActiveFocus()
            Keys.onPressed: ev => { root.end(); ev.accepted = true }
        }

        // ---------------------------------------------------------------- clock: the time, drifting so nothing burns in
        Item {
            visible: root.style === "clock"
            anchors.fill: parent
            Column {
                id: clock
                property real t: 0
                x: (parent.width - width) / 2 + Math.sin(t / 37) * (parent.width - width) * 0.32
                y: (parent.height - height) / 2 + Math.cos(t / 53) * (parent.height - height) * 0.30
                spacing: 4
                Text {
                    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                    id: time
                    anchors.horizontalCenter: parent.horizontalCenter
                    textFormat: Text.PlainText
                    text: Qt.formatTime(new Date(), "HH:mm")
                    color: root.ink
                    font.family: Theme.fontDisplay
                    font.pixelSize: Math.round(root.height / 6)
                }
                Text {
                    id: date
                    anchors.horizontalCenter: parent.horizontalCenter
                    textFormat: Text.PlainText
                    text: Qt.formatDate(new Date(), "dddd d MMMM")
                    color: Qt.alpha(root.ink, 0.6)
                    font.family: Theme.font
                    font.pixelSize: Math.round(root.height / 32)
                }
                Timer {
                    interval: 1000; running: root.style === "clock"; repeat: true
                    onTriggered: { clock.t += 1; time.text = Qt.formatTime(new Date(), "HH:mm"); date.text = Qt.formatDate(new Date(), "dddd d MMMM") }
                }
            }
        }

        // ---------------------------------------------------------------- starfield: points leaving the middle
        Item {
            id: stars
            visible: root.style === "starfield"
            anchors.fill: parent
            property int tick: 0
            Timer { interval: 40; running: stars.visible; repeat: true; onTriggered: stars.tick++ }
            Repeater {
                model: stars.visible ? 140 : 0
                Rectangle {
                    required property int index
                    // a fixed direction and speed per star; its distance from the middle grows and wraps
                    readonly property real angle: (index * 2.39996) % (2 * Math.PI)
                    readonly property real speed: 0.004 + (index * 7919 % 100) / 100 * 0.012
                    readonly property real d: ((index * 0.137) + stars.tick * speed) % 1
                    x: stars.width / 2 + Math.cos(angle) * d * stars.width * 0.75
                    y: stars.height / 2 + Math.sin(angle) * d * stars.height * 0.75
                    width: 1 + Math.round(d * 3); height: width
                    color: Qt.alpha(index % 9 === 0 ? root.ink : "#ffffff", 0.25 + d * 0.75)
                }
            }
        }

        // ---------------------------------------------------------------- bounce: a word off the edges
        Item {
            id: field
            visible: root.style === "bounce"
            anchors.fill: parent
            Text {
                id: word
                textFormat: Text.PlainText
                text: Config.screensaverText || "ZORIA"
                color: root.ink
                font.family: Theme.fontDisplay
                font.pixelSize: Math.round(root.height / 10)
                font.bold: true
                property real vx: 2.2
                property real vy: 1.6
                x: 40; y: 60
                Timer {
                    interval: 16; running: field.visible; repeat: true
                    onTriggered: {
                        let nx = word.x + word.vx, ny = word.y + word.vy
                        if (nx < 0 || nx + word.width > field.width) { word.vx = -word.vx; nx = Math.max(0, Math.min(field.width - word.width, nx)) }
                        if (ny < 0 || ny + word.height > field.height) { word.vy = -word.vy; ny = Math.max(0, Math.min(field.height - word.height, ny)) }
                        word.x = nx; word.y = ny
                    }
                }
            }
        }
        // "blank": nothing but black
    }
}
