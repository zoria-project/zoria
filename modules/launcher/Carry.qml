// Carry.qml — a file taken from the launcher's list and dropped into a window (the user, 2026-12-22: "ta, wariant ze
// znikającym launcherem"). The row hangs by the pointer, the launcher is gone from sight meanwhile, and the window the file
// would go to has a frame. The program gets the file's address and does with it what it does with any file; the file itself
// stays where it is. Dropped beside the windows, or after Esc, the launcher is back as it was.
// The launcher's own window stays there all the time, seen through and letting the pointer through: a drag ends with the
// window it began in. Only the compositor knows what lies under the pointer meanwhile (tools/helper/carry.cpp).
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

Item {
    id: root
    property bool out: false                   // the launcher is not to be seen; after a drop it stays so until it is opened again
    property bool busy: false                  // on its way
    property bool asking: false                // Hyprland: over, and not yet known how (see settle)
    property bool back: false                  // Esc: it is there again, and what is let go of falls into it
    property var held: null                    // the row pressed, not yet moved: { row, x, y }
    property var image: null                   // kept as long as the drag needs its address
    property var at: null                      // { output, x, y, window }, as the helper says
    readonly property var over: busy && out && at ? at.window : null
    readonly property var overScreen: over ? Quickshell.screens.find(s => s.name === at.output) || null : null

    // for the rows' mouse areas
    function pressed(row, ev) { held = row && row.kind === "file" && ev.button === Qt.LeftButton ? { row: row, x: ev.x, y: ev.y } : null }
    function moved(area, ev) {
        if (!held || out || !area.pressed || Math.hypot(ev.x - held.x, ev.y - held.y) < Application.styleHints.startDragDistance) return
        const file = held.row.file
        held = null
        tile.file = file
        if (!tile.grabToImage(got => { if (area.pressed) go(file, got) })) go(file, null)
    }
    function go(file, got) {
        image = got
        back = false
        at = null
        hand.Drag.imageSource = got ? got.url : ""
        hand.Drag.mimeData = { "text/uri-list": ["file://" + file.path.split("/").map(encodeURIComponent).join("/")] }
        hand.Drag.active = true                // returns when it is over
    }
    function done(taken) {
        busy = asking = back = false
        if (taken) Ui.launcher = false; else out = false
    }
    Connections { target: Ui; function onLauncherChanged() { if (Ui.launcher) { root.out = false; if (settle.running) { settle.stop(); root.busy = root.asking = false } } } }
    function called(app, title) {
        const e = app ? DesktopEntries.byId(app) || DesktopEntries.heuristicLookup(app) : null
        return e && e.name ? e.name : title || app
    }

    Item {
        id: hand
        Drag.dragType: Drag.Automatic
        Drag.supportedActions: Qt.CopyAction   // never a move: the file stays
        Drag.hotSpot: Qt.point(0, 0)
        Drag.onDragStarted: root.busy = root.out = true
        Drag.onDragFinished: action => {
            root.image = null
            if (action !== Qt.IgnoreAction || root.back || !Compositor.hyprland) root.done(action !== Qt.IgnoreAction && !root.back)
            else { root.asking = true; settle.restart() }
        }
    }
    // Hyprland never says what became of the file: taken, refused and Esc all end alike. But the pointer is over a window or it is
    // not, and after an Esc the launcher's field sees that key go up (its going down is lost in Qt's own drag loop).
    Timer { id: settle; interval: 350; onTriggered: root.done(root.at !== null && root.at.window !== null) }
    function keyUp(ev) { if (asking && ev.key === Qt.Key_Escape) { settle.stop(); done(false); ev.accepted = true } }

    // what hangs by the pointer: beside its tip, so the tip stays free
    Item {
        id: tile
        property var file: null
        x: -4000
        width: plate.width + 14
        height: plate.height + 14
        Rectangle {
            id: plate
            x: 14; y: 14
            width: Math.min(340, Math.max(name.implicitWidth, place.implicitWidth) + 20)
            height: name.implicitHeight + place.implicitHeight + 12
            radius: Theme.tonal ? Theme.soft(8) : Math.min(Theme.radius, 6)
            color: Theme.accent
            border { width: 1; color: Theme.bg }           // its own edge: seen on a window of the same colour too
            Txt {
                id: name
                x: 10; y: 6
                width: parent.width - 20
                text: tile.file ? Theme.g(tile.file.dir ? 0xF024B : tile.file.picture ? 0xF02E9 : 0xF0219) + "  " + tile.file.name : ""
                color: Theme.onAccent
                font.bold: true
                elide: Text.ElideMiddle
            }
            Txt {
                id: place
                x: 10; y: name.y + name.implicitHeight
                width: parent.width - 20
                text: tile.file ? tile.file.place : ""
                color: Theme.onAccent
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideMiddle
            }
        }
    }

    Process {
        running: root.busy && (Compositor.hyprland || Compositor.wayfire)
        stdinEnabled: true
        command: [Quickshell.shellPath("bin/zoria-helper"), "carry", Compositor.hyprland ? "hyprland" : "wayfire"]
        stdout: SplitParser {
            onRead: line => {
                let a = null
                try { a = JSON.parse(line) } catch (e) { return }
                if (a.esc) { root.back = true; root.out = false } else root.at = a
            }
        }
    }

    LazyLoader {
        active: root.overScreen !== null
        PanelWindow {
            screen: root.overScreen
            anchors { top: true; bottom: true; left: true; right: true }
            exclusionMode: ExclusionMode.Ignore
            color: "transparent"
            WlrLayershell.namespace: "zoria-carry"
            WlrLayershell.layer: WlrLayer.Overlay
            WlrLayershell.keyboardFocus: WlrKeyboardFocus.None
            mask: Region {}
            Rectangle {
                visible: root.over !== null
                x: root.over ? root.over.x : 0
                y: root.over ? root.over.y : 0
                width: root.over ? root.over.w : 0
                height: root.over ? root.over.h : 0
                color: "transparent"
                border.width: 4                            // dark, light, dark: seen on any window
                border.color: Theme.bg
                radius: Theme.radius
                Rectangle { anchors { fill: parent; margins: 1 } color: "transparent"; border { width: 2; color: Theme.accent } radius: Math.max(0, parent.radius - 1) }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height - height - 12
                    width: Math.min(parent.width - 24, into.implicitWidth + 20)
                    height: into.implicitHeight + 8
                    radius: Theme.tonal ? Theme.soft(height / 2) : Math.min(Theme.radius, 6)
                    color: Theme.accent
                    border { width: 1; color: Theme.bg }
                    Txt {
                        id: into
                        anchors.fill: parent
                        anchors.leftMargin: 10; anchors.rightMargin: 10
                        horizontalAlignment: Text.AlignHCenter
                        text: root.over ? "drop into " + root.called(root.over.app, root.over.title) : ""
                        color: Theme.onAccent
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
