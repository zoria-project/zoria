// JumpList.qml — right-click menu of a taskbar icon: Recent, Tasks, Pin, Close (PRESETS 6.8).
// "Recent" is the apps you launch most (services/Usage); per-document history needs app cooperation.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PopupWindow {
    id: root
    required property var barWindow
    property Item anchorItem: null
    property var entry: null            // DesktopEntry or null
    property string appKey: ""          // pin id / window class
    property var wins: []               // [{id, cls}]
    property bool shown: false
    function open() { shown = true }
    function close() { shown = false }

    readonly property bool pinned: Pins.has(appKey)
    function setPinned(on) { Pins.set(appKey, on) }
    readonly property var recent: {
        Usage.hits
        const out = []
        for (const id of Object.keys(Usage.hits)) {
            if (id === appKey) continue
            const e = DesktopEntries.byId(id)
            if (e) out.push({ id: id, entry: e, score: Usage.score(id) })
        }
        out.sort((a, b) => b.score - a.score)
        return out.slice(0, 4)
    }

    anchor.item: anchorItem
    anchor.edges: Config.barPosition === "bottom" ? Edges.Top : Edges.Bottom
    anchor.gravity: Config.barPosition === "bottom" ? Edges.Top : Edges.Bottom
    // the same gap to the bar as the bar's other popups (components/PopupPlacement.qml)
    PopupPlacement { id: placement; anchorWindow: root.barWindow }
    property int barClearance: 0
    anchor.margins.top: Config.barPosition === "bottom" ? -(placement.breath + barClearance) : 0
    anchor.margins.bottom: Config.barPosition === "bottom" ? 0 : -(placement.breath + barClearance)
    anchor.adjustment: PopupAdjustment.All
    implicitWidth: 230
    implicitHeight: col.implicitHeight + 16
    color: "transparent"
    grabFocus: true
    visible: shown
    onVisibleChanged: { if (visible) barClearance = placement.clearanceOf(anchorItem); else shown = false }
    BackgroundEffect.blurRegion: glass.blurRegion

    readonly property color ink: Theme.lightInk ? Theme.fg : "#1e1e1e"
    readonly property color hot: Theme.lightInk ? Theme.alpha(Theme.accent, 0.3) : "#cde8ff"
    readonly property color hotLine: Theme.lightInk ? Theme.accent : "#7da2ce"

    GlassFrame {
        id: glass
        anchors.fill: parent
        focus: true
        Keys.onEscapePressed: root.close()
        Column {
            id: col
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            anchors.margins: 3
            spacing: 1

            Text { x: 8; height: 22; verticalAlignment: Text.AlignVCenter; textFormat: Text.PlainText; text: root.entry ? root.entry.name : root.appKey; font.bold: true; color: root.ink; font.pixelSize: Theme.fontNormal; font.family: Theme.font }
            Rectangle { width: parent.width; height: 1; color: "#c9d5e3" }

            Text { visible: root.recent.length > 0; x: 8; height: 20; verticalAlignment: Text.AlignVCenter; text: "Recent"; color: "#5b6675"; font.pixelSize: Theme.fontSmall; font.family: Theme.font }
            Repeater {
                model: root.recent
                StartLink {
                    required property var modelData
                    width: col.width
                    ink: root.ink; hoverFill: root.hot; hoverBorder: root.hotLine
                    label: modelData.entry.name
                    onClicked: { root.close(); Usage.bump(modelData.id); AppStart.run(modelData.entry) }
                }
            }
            Rectangle { visible: root.recent.length > 0; width: parent.width; height: 1; color: "#c9d5e3" }

            Text { x: 8; height: 20; verticalAlignment: Text.AlignVCenter; text: "Tasks"; color: "#5b6675"; font.pixelSize: Theme.fontSmall; font.family: Theme.font }
            StartLink {
                visible: !!root.entry
                width: col.width; height: visible ? 26 : 0
                ink: root.ink; hoverFill: root.hot; hoverBorder: root.hotLine
                label: "Open new window"
                onClicked: { root.close(); if (root.entry) AppStart.run(root.entry) }
            }
            Repeater {
                model: root.wins.length > 1 ? root.wins : []
                StartLink {
                    required property var modelData
                    required property int index
                    width: col.width
                    ink: root.ink; hoverFill: root.hot; hoverBorder: root.hotLine
                    label: "Window " + (index + 1)
                    onClicked: { root.close(); Windows.activate(modelData.id) }
                }
            }
            Rectangle { width: parent.width; height: 1; color: "#c9d5e3" }
            StartLink {
                width: col.width
                ink: root.ink; hoverFill: root.hot; hoverBorder: root.hotLine
                label: root.pinned ? "Unpin this program from taskbar" : "Pin this program to taskbar"
                onClicked: { root.close(); root.setPinned(!root.pinned) }
            }
            StartLink {
                visible: root.wins.length > 0
                width: col.width; height: visible ? 26 : 0
                ink: root.ink; hoverFill: root.hot; hoverBorder: root.hotLine
                label: root.wins.length > 1 ? "Close all windows" : "Close window"
                onClicked: { root.close(); for (const w of root.wins) Windows.closeWindow(w.id) }
            }
        }
    }
}
