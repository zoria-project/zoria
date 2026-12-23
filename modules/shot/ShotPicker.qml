// ShotPicker.qml — pointing at what a screenshot is of (services/ShotPick.qml), on every screen at once: the desktop
// dims, and a small bar at the foot says who asks and what is picked: a screen, a window, an area. Drag an area, or
// click a window or a screen: that is the answer. S, W, A or Tab change what is picked, Enter takes the marked window
// or screen, Esc or a right click leaves with nothing taken.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

Scope {
    id: root
    property string at: ""                                      // the screen the pointer is on

    Variants {
        model: Quickshell.screens
        PanelWindow {
            id: win
            required property var modelData
            screen: modelData
            readonly property string output: modelData.name
            readonly property bool first: modelData === Quickshell.screens[0]
            readonly property bool here: root.at === output || (root.at === "" && first)
            readonly property var mine: ShotPick.windows ? Scan.on(output) : []
            property var hot: null                              // the window under the pointer
            property point from: Qt.point(0, 0)
            property rect area: Qt.rect(0, 0, 0, 0)
            property bool dragging: false
            // what is lit on this screen now; an empty one: all of it is dim
            readonly property rect lit: ShotPick.mode === "area" ? area
                : ShotPick.mode === "screen" ? (here ? Qt.rect(0, 0, width, height) : Qt.rect(0, 0, 0, 0))
                : hot ? clipped(hot) : Qt.rect(0, 0, 0, 0)
            readonly property bool any: lit.width > 0 && lit.height > 0

            anchors { top: true; bottom: true; left: true; right: true }
            exclusionMode: ExclusionMode.Ignore
            color: "transparent"
            visible: ShotPick.active                            // gone at once: a fade would be in the picture
            WlrLayershell.namespace: "zoria-shot"
            WlrLayershell.layer: WlrLayer.Overlay
            WlrLayershell.keyboardFocus: ShotPick.active && first ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

            property string pressedIn: ""
            function clipped(w) {
                const x = Math.max(0, w.x), y = Math.max(0, w.y)
                return Qt.rect(x, y, Math.min(width, w.x + w.w) - x, Math.min(height, w.y + w.h) - y)
            }
            function windowAt(x, y) {                           // of those that hold the point, the smallest (as in the scanner)
                let best = null
                const over = (a, b) => a.front !== undefined && b.front !== undefined ? a.front < b.front : a.w * a.h < b.w * b.h          // the one on top, when that is known
                for (const w of mine) if (x >= w.x && x < w.x + w.w && y >= w.y && y < w.y + w.h && (!best || over(w, best))) best = w
                return best
            }
            function send(kind, r) {
                ShotPick.answer(kind + " " + Math.round(modelData.x + r.x) + "," + Math.round(modelData.y + r.y) + " " + Math.round(r.width) + "x" + Math.round(r.height))
            }
            function take() {
                if (ShotPick.mode === "screen") ShotPick.answer("screen " + (root.at || output))
                else if (ShotPick.mode === "window" && hot && any) send("window", lit)
            }
            Connections {
                target: ShotPick
                function onModeChanged() { win.area = Qt.rect(0, 0, 0, 0); win.dragging = false }
                function onActiveChanged() { win.area = Qt.rect(0, 0, 0, 0); win.dragging = false; win.hot = null; if (!ShotPick.active) root.at = "" }
            }

            // the dark, in four pieces around what is lit
            readonly property color dark: Theme.alpha("#000000", 0.42)
            Rectangle { color: win.dark; x: 0; y: 0; width: win.width; height: win.any ? win.lit.y : win.height }
            Rectangle { color: win.dark; visible: win.any; x: 0; y: win.lit.y + win.lit.height; width: win.width; height: Math.max(0, win.height - y) }
            Rectangle { color: win.dark; visible: win.any; x: 0; y: win.lit.y; width: win.lit.x; height: win.lit.height }
            Rectangle { color: win.dark; visible: win.any; x: win.lit.x + win.lit.width; y: win.lit.y; width: Math.max(0, win.width - x); height: win.lit.height }

            Rectangle {
                visible: win.any
                x: win.lit.x; y: win.lit.y; width: win.lit.width; height: win.lit.height
                color: "transparent"
                border.width: 2
                border.color: Theme.accent
            }
            Rectangle {                                         // what it is and how large, at its corner
                visible: win.any && ShotPick.mode !== "screen"
                readonly property bool above: win.lit.y >= height + 6
                x: Math.max(4, Math.min(win.lit.x, win.width - width - 4))
                y: above ? win.lit.y - height - 6 : win.lit.y + 8
                width: said.implicitWidth + 16; height: said.implicitHeight + 8
                radius: Math.min(Theme.radius, height / 2)
                color: Theme.bg
                border.width: 1; border.color: Theme.line
                Txt {
                    id: said
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: (ShotPick.mode === "window" && win.hot ? Scan.appName(win.hot.app) + ", " : "") + Math.round(win.lit.width) + " × " + Math.round(win.lit.height)
                }
            }

            MouseArea {
                id: mouse
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                cursorShape: ShotPick.mode === "area" ? Qt.CrossCursor : Qt.PointingHandCursor
                function look(m) {
                    root.at = win.output
                    if (win.dragging) win.area = Qt.rect(Math.min(win.from.x, m.x), Math.min(win.from.y, m.y), Math.abs(m.x - win.from.x), Math.abs(m.y - win.from.y))
                    win.hot = win.windowAt(m.x, m.y)
                }
                onPositionChanged: m => {
                    const x = Math.max(0, Math.min(win.width, m.x)), y = Math.max(0, Math.min(win.height, m.y))
                    look({ x: x, y: y })
                }
                onExited: if (!win.dragging) win.hot = null
                onPressed: m => {
                    look(m)
                    win.pressedIn = ShotPick.mode
                    if (m.button === Qt.RightButton) { ShotPick.cancel(); return }
                    if (ShotPick.mode === "area") { win.from = Qt.point(m.x, m.y); win.area = Qt.rect(m.x, m.y, 0, 0); win.dragging = true }
                }
                onReleased: m => {
                    if (m.button !== Qt.LeftButton || win.pressedIn !== ShotPick.mode) return          // the kind was switched in the middle of a drag
                    if (ShotPick.mode !== "area") { win.take(); return }
                    if (!win.dragging) return
                    win.dragging = false
                    if (win.area.width >= 4 && win.area.height >= 4) win.send("area", win.area)
                    else win.area = Qt.rect(0, 0, 0, 0)         // a click is not an area: drag again
                }
            }

            Box {                                               // who asks, and what is picked
                visible: win.here && !win.dragging
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Math.max(48, parent.height * 0.08)
                width: row.implicitWidth + 24; height: row.implicitHeight + 20
                MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons }     // a click on the bar takes nothing
                Row {
                    id: row
                    anchors.centerIn: parent
                    spacing: 6
                    Txt {
                        visible: ShotPick.who !== ""
                        anchors.verticalCenter: parent.verticalCenter
                        rightPadding: 8
                        textFormat: Text.PlainText
                        text: "For " + ShotPick.who
                        color: Theme.fgDim
                    }
                    Repeater {
                        model: ShotPick.modes
                        delegate: Btn {
                            required property string modelData
                            quiet: true
                            fontSize: Theme.fontNormal
                            label: ({ screen: "Screen", window: "Window", area: "Area" })[modelData]
                            active: ShotPick.mode === modelData
                            activeFocusOnTab: false
                            onClicked: { ShotPick.mode = modelData; keys.forceActiveFocus() }
                        }
                    }
                    Btn { quiet: true; fontSize: Theme.fontNormal; label: "Cancel"; activeFocusOnTab: false; onClicked: ShotPick.cancel() }
                }
            }

            Item {
                id: keys
                focus: true
                anchors.fill: parent
                Keys.onPressed: e => {
                    e.accepted = true
                    if (e.key === Qt.Key_Escape) ShotPick.cancel()
                    else if (e.key === Qt.Key_Tab) ShotPick.cycle(1)
                    else if (e.key === Qt.Key_Backtab) ShotPick.cycle(-1)
                    else if (e.key === Qt.Key_S) ShotPick.mode = "screen"
                    else if (e.key === Qt.Key_W && ShotPick.windows) ShotPick.mode = "window"
                    else if (e.key === Qt.Key_A) ShotPick.mode = "area"
                    else if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && !e.isAutoRepeat) root.enter()
                }
            }
            Component.onCompleted: root.all.push(win)
            Component.onDestruction: { const i = root.all.indexOf(win); if (i >= 0) root.all.splice(i, 1) }
        }
    }
    property var all: []
    function enter() { const w = all.find(x => x.here); if (w) w.take() }        // the keyboard is on one screen, the pointer may be on another
}
