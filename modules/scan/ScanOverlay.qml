// ScanOverlay.qml — the window scanner (Super+I, `ui:scanner`) and the window menu (a right click in the scanner,
// Super+Alt+I for the focused window), one transparent layer over every screen. It only looks: nothing about a window
// changes until you pick something from its menu.
//   In the scanner every window in front is marked where it is, with its program's load (services/Scan.qml); the one
//   that costs most stands out. Click a window to choose it, right- or middle-click it for its menu (hold the middle
//   button, move, let go: the field in that direction), double-click to bring it forward and leave; Tab goes through
//   the windows, Enter opens the chosen one's menu, Esc leaves. A middle click on any window opens its menu too.
//   Config.scannerStyle picks the look: "hud" (corner marks, tags, a readout and a wheel) or "inspector" (dashed
//   outlines, an Inspector panel and a column menu).
// Where the compositor does not say where windows are (labwc, KWin) the scanner is a list instead.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

Scope {
    id: root
    readonly property bool hud: Config.scannerStyle !== "inspector"

    Variants {
        model: Quickshell.screens
        PanelWindow {
            id: screenWin
            required property var modelData
            screen: modelData
            readonly property string output: modelData.name
            // the keyboard goes to one screen: the focused one as the compositor says, else the first
            readonly property bool keyed: Quickshell.screens.length === 1
                || (Scan.focusedOutput !== "" ? Scan.focusedOutput === output : modelData === Quickshell.screens[0])
            readonly property bool menuHere: Scan.menuFor !== "" && !!Scan.menuWin && (Scan.menuOutput !== "" ? Scan.menuOutput === output : keyed)
            readonly property var mine: Scan.placed ? Scan.on(output) : []
            property string hot: ""                             // the window under the pointer
            property bool held: false                           // the middle button that opened the menu is still down
            property bool justHeld: false

            anchors { top: true; bottom: true; left: true; right: true }
            exclusionMode: ExclusionMode.Ignore
            color: "transparent"
            visible: rev.shown
            WlrLayershell.namespace: "zoria-scan"
            WlrLayershell.layer: WlrLayer.Overlay
            WlrLayershell.keyboardFocus: Scan.wanted && keyed ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

            // the window at a point: of those that hold it, the smallest (a floating one over a tiled one)
            function windowAt(x, y) {
                let best = null
                const over = (a, b) => a.front !== undefined && b.front !== undefined ? a.front < b.front : a.w * a.h < b.w * b.h          // the one on top, when that is known
                for (const w of mine) if (x >= w.x && x < w.x + w.w && y >= w.y && y < w.y + w.h && (!best || over(w, best))) best = w
                return best
            }
            function openMenuAt(w, x, y) { if (w) Scan.openMenu(w.id, Scan.placed ? w.output || output : output, x, y) }
            function cycle(d) {
                const list = mine.slice().sort((a, b) => a.y - b.y || a.x - b.x)
                if (list.length === 0) return
                const i = list.findIndex(w => w.id === Scan.target)
                Scan.target = list[(i < 0 ? (d > 0 ? 0 : list.length - 1) : (i + d + list.length) % list.length)].id
            }

            Reveal { id: rev; anchors.fill: parent; open: Scan.wanted; edge: "top"; distance: 0
                Rectangle {                                     // the room dims a little, more for the scanner
                    anchors.fill: parent
                    color: Theme.alpha(root.hud ? Theme.bg : "#000000", Ui.scanner ? (root.hud ? 0.42 : 0.16) : 0.08)
                }
                Rectangle {                                     // the sweep: one pass of a line down the screen as it opens
                    id: sweep
                    visible: root.hud && Ui.scanner && !Config.reducedMotion && y < screenWin.height
                    width: parent.width; height: 2
                    y: screenWin.height
                    color: Theme.alpha(Theme.markInk, 0.7)
                    Rectangle { anchors.bottom: parent.top; width: parent.width; height: 60
                        gradient: Gradient { GradientStop { position: 0; color: "transparent" } GradientStop { position: 1; color: Theme.alpha(Theme.markInk, 0.10) } } }
                    NumberAnimation on y { id: sweepRun; from: 0; to: screenWin.height; duration: 650; easing.type: Easing.InOutQuad; running: false }
                }
                Connections {
                    target: Ui
                    function onScannerChanged() { if (Ui.scanner && root.hud && !Config.reducedMotion) sweepRun.restart() }
                }

                MouseArea {                                     // the screen: choose, open a menu, leave; and the pointer of an open menu
                    id: screenMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    // the middle button is the compositor's on Hyprland and Wayfire (it comes as ui:winmenu-pointer and
                    // -release, and Wayfire passes the click on as well: taking it here too would do it twice); labwc binds
                    // it on windows only, so over this layer it is ours, and so is a plain one when the ring is on Super or off
                    acceptedButtons: Compositor.labwc || Config.ringButton !== "middle" ? Qt.LeftButton | Qt.RightButton | Qt.MiddleButton : Qt.LeftButton | Qt.RightButton
                    readonly property var menu: menuLoader.item
                    onPositionChanged: mouse => {
                        if (menu) { menu.pointAt(mouse.x - menuLoader.x, mouse.y - menuLoader.y); return }
                        if (Ui.scanner) { const w = screenWin.windowAt(mouse.x, mouse.y); screenWin.hot = w ? w.id : "" }
                    }
                    onExited: screenWin.hot = ""
                    onWheel: wheel => { if (menu) menu.scroll(wheel.angleDelta.y); wheel.accepted = true }
                    // in the scanner a middle press on a window puts its menu out at once: held, moved and let go past
                    // the middle it takes that field; let go where it was pressed, the menu stays for a click
                    onPressed: mouse => {
                        if (mouse.button !== Qt.MiddleButton || menu || !Ui.scanner || (mouse.modifiers & Qt.MetaModifier)) return
                        const w = screenWin.windowAt(mouse.x, mouse.y)
                        if (w) { screenWin.held = true; screenWin.openMenuAt(w, mouse.x, mouse.y) }
                    }
                    onReleased: mouse => {
                        if (mouse.button !== Qt.MiddleButton || !screenWin.held) return
                        screenWin.held = false
                        screenWin.justHeld = true
                        if (menu) menu.release()
                    }
                    onClicked: mouse => {
                        if (screenWin.justHeld) { screenWin.justHeld = false; return }     // the release of the press that opened it
                        if (menu) { if (mouse.button === Qt.RightButton) Scan.closeMenu(); else menu.pick(); return }
                        if (Scan.menuFor !== "") { Scan.closeMenu(); return }           // a click beside a menu on another screen
                        if (!Ui.scanner) return
                        const w = screenWin.windowAt(mouse.x, mouse.y)
                        if (mouse.button !== Qt.LeftButton) { if (w) screenWin.openMenuAt(w, mouse.x, mouse.y); return }
                        if (w) Scan.target = w.id
                        else if (Scan.target !== "") Scan.target = ""
                        else Ui.scanner = false
                    }
                    onDoubleClicked: mouse => {
                        const w = Ui.scanner && !menu ? screenWin.windowAt(mouse.x, mouse.y) : null
                        if (w) { Scan.focus(w); Ui.scanner = false }
                    }
                }

                Repeater {                                      // the windows, marked where they are
                    model: Ui.scanner ? screenWin.mine : []
                    delegate: ScanFrame {
                        required property var modelData
                        required property int index
                        win: modelData
                        hud: root.hud
                        hot: modelData.id === screenWin.hot
                        // windows opened at one place: their tags stand one above the other instead of on each other
                        stack: screenWin.mine.slice(0, index).filter(o => Math.abs(o.x - modelData.x) < 24 && Math.abs(o.y - modelData.y) < 24).length
                        z: chosen || hot ? 2 : 0
                    }
                }

                // ------------------------------------------------------------------------ hud: the readout
                Rectangle {
                    visible: root.hud && Ui.scanner && screenWin.keyed && Scan.placed
                    x: 24; y: screenWin.height - height - 24
                    width: readout.implicitWidth + 24; height: readout.implicitHeight + 14
                    color: Theme.alpha(Theme.bg, 0.92)
                    border.width: 1; border.color: Theme.alpha(Theme.markInk, 0.5)
                    Rectangle { width: 3; height: parent.height; color: Theme.markInk }
                    Column {
                        id: readout
                        x: 14; y: 7
                        spacing: 2
                        readonly property real cpu: Scan.windows.reduce((s, w, i, a) => s + (a.findIndex(x => x.pid === w.pid) === i ? (w.cpu || 0) : 0), 0)
                        readonly property real mem: Scan.windows.reduce((s, w, i, a) => s + (a.findIndex(x => x.pid === w.pid) === i ? (w.mem || 0) : 0), 0)
                        Row {
                            spacing: 8
                            Txt { text: Theme.gScan; color: Theme.markInk; font.pixelSize: Theme.fontNormal }
                            Txt { text: "SCAN"; color: Theme.markInk; font.family: Theme.fontDisplay; font.bold: true; font.pixelSize: Theme.fontNormal }
                            Txt { anchors.verticalCenter: parent.verticalCenter; text: Scan.ready ? Scan.windows.length + " WINDOWS   CPU " + Scan.percent(readout.cpu) + "   MEM " + Scan.size(readout.mem) : "ACQUIRING…"; color: Theme.fg; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall }
                        }
                        Txt {
                            visible: !!Scan.heaviest
                            text: Scan.heaviest ? "TARGET  " + Scan.appName(Scan.heaviest.app).toUpperCase() + "  " + Scan.percent(Scan.heaviest.cpu) : ""
                            color: Theme.critical; font.family: Theme.terminalFont; font.bold: true; font.pixelSize: Theme.fontSmall
                        }
                        Txt {
                            text: "CLICK SELECT · RIGHT CLICK MENU · DOUBLE CLICK GO · TAB NEXT · ESC LEAVE"
                            color: Theme.fgDim; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall - 2
                        }
                    }
                }

                // ------------------------------------------------------------------------ inspector: the panel
                ScanInspector {
                    visible: !root.hud && Ui.scanner && screenWin.keyed
                    // clear of the bar, and of a dock standing at the right edge (the NeXT dock)
                    x: screenWin.width - width - (Config.dockStyle === "nextstep" && Config.desktopLayout !== "panel" && Config.desktopLayout !== "bar" ? 100 : 28)
                    y: Config.barPosition === "top" ? Config.barHeight + Config.barMargin + 24 : 28
                    onMenuWanted: (w, x, y) => screenWin.openMenuAt(w, x, y)
                }

                // ------------------------------------------------------------------------ labwc, KWin: a list
                ScanList {
                    visible: !Scan.placed && Ui.scanner && screenWin.keyed
                    hud: root.hud
                    anchors.centerIn: parent
                    onMenuWanted: (w, x, y) => screenWin.openMenuAt(w, x, y)
                }

                // ------------------------------------------------------------------------ the menu
                Loader {
                    id: menuLoader
                    active: screenWin.menuHere
                    readonly property real wantX: Scan.menuX < 0 ? screenWin.width / 2 : Scan.menuX
                    readonly property real wantY: Scan.menuY < 0 ? screenWin.height / 2 : Scan.menuY
                    // the wheel centres on the pointer; the column hangs from it
                    x: item ? Math.max(0, Math.min(screenWin.width - item.width, root.hud ? wantX - item.width / 2 : wantX)) : 0
                    y: item ? Math.max(0, Math.min(screenWin.height - item.height, root.hud ? wantY - item.height / 2 : wantY)) : 0
                    sourceComponent: root.hud ? wheelComponent : columnComponent
                }
                Component { id: wheelComponent; ScanWheel { win: Scan.menuWin } }
                Component { id: columnComponent; ScanColumn { win: Scan.menuWin } }
            }

            Item {
                id: keys
                anchors.fill: parent
                focus: true
                Keys.onPressed: ev => {
                    if (menuLoader.item && menuLoader.item.key(ev)) { ev.accepted = true; return }
                    const k = ev.key
                    if (k === Qt.Key_Escape) { if (Scan.menuFor !== "") Scan.closeMenu(); else Ui.scanner = false }
                    else if (!Ui.scanner) return
                    else if (k === Qt.Key_Tab || k === Qt.Key_Down || k === Qt.Key_Right) screenWin.cycle(1)
                    else if (k === Qt.Key_Backtab || k === Qt.Key_Up || k === Qt.Key_Left) screenWin.cycle(-1)
                    else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space) {
                        const w = Scan.targetWin
                        if (w) screenWin.openMenuAt(w, Scan.placed ? w.x + w.w / 2 : -1, Scan.placed ? w.y + w.h / 2 : -1)
                    } else return
                    ev.accepted = true
                }
            }
            function grab() { if (keyed) keys.forceActiveFocus() }
            onVisibleChanged: if (visible) grab()
            onKeyedChanged: grab()
            Connections {
                target: Scan
                function onWantedChanged() { if (Scan.wanted) screenWin.grab() }
                // the compositor has the middle button: its release and its clicks come from there
                function onReleased() { if (screenWin.menuHere && menuLoader.item) menuLoader.item.release() }
                function onPicked() { if (screenWin.menuHere && menuLoader.item) menuLoader.item.pick() }
            }
            Component.onCompleted: grab()
        }
    }
}
