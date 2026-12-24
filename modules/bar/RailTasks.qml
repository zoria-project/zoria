// RailTasks.qml — the open windows down a side bar: narrow, one picture per application; wide, a line per window with its
// title. The one in front has a mark on the bar's inner edge. A click brings it up, or puts it away when it is in front; the
// middle button opens another, the right one the window's menu. It takes the height it needs and scrolls when there is less.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

Flickable {
    id: root
    property var rail: null
    property bool showPins: false                // with the dock put away the bar holds the pinned applications too
    readonly property bool wide: !!rail && rail.wide
    readonly property int line: wide ? 34 : 36
    readonly property var entries: {
        DesktopEntries.applications.values
        const wins = Windows.dockWindows, out = []
        const entryOf = id => DesktopEntries.byId(id) || DesktopEntries.heuristicLookup(id)
        const used = {}
        for (const id of (showPins ? Pins.current : [])) {
            const e = DesktopEntries.byId(id)
            if (!e) continue
            const keys = [id.toLowerCase(), id.split(".").pop().toLowerCase()].concat(e.command && e.command.length ? [String(e.command[0]).split("/").pop().toLowerCase()] : [])
            const mine = wins.filter(w => keys.indexOf(w.cls) >= 0)
            for (const w of mine) used[w.id] = true
            if (wide && mine.length) for (const w of mine) out.push({ cls: w.cls, entry: e, wins: [w] })
            else out.push({ cls: id, entry: e, wins: mine })
        }
        const by = {}
        for (const w of wins) {
            if (used[w.id]) continue
            if (!wide && by[w.cls]) { by[w.cls].wins.push(w); continue }
            const one = { cls: w.cls, entry: entryOf(w.cls), wins: [w] }
            by[w.cls] = one
            out.push(one)
        }
        return out
    }
    readonly property int least: Math.min(entries.length, 3) * line
    implicitWidth: rail ? rail.room : 0
    implicitHeight: entries.length * line
    contentHeight: implicitHeight
    clip: true
    interactive: contentHeight > height + 1
    boundsBehavior: Flickable.StopAtBounds

    Column {
        width: root.width
        Repeater {
            model: root.entries.length
            Item {
                id: task
                required property int index
                readonly property var one: root.entries[index] || ({ cls: "", entry: null, wins: [] })
                readonly property var wins: one.wins
                readonly property bool front: wins.some(w => w.id === Windows.activeId)
                readonly property string name: one.entry ? one.entry.name : one.cls
                readonly property string title: root.wide && wins.length ? String((wins[0].id && wins[0].id.title) || "") : ""
                width: root.width; height: root.line
                Accessible.name: title || name
                Rectangle {
                    anchors.fill: parent; anchors.topMargin: 1; anchors.bottomMargin: 1
                    radius: Theme.tonal ? 10 : Math.min(6, Theme.radius)
                    color: Theme.aeroBar ? (task.front ? Qt.alpha("white", 0.22) : mouse.containsMouse ? Qt.alpha("white", 0.14) : "transparent")
                        : task.front ? Theme.alpha(Theme.barInk, 0.12) : mouse.containsMouse ? Theme.alpha(Theme.barInk, 0.07) : "transparent"
                }
                Rectangle {                              // the mark of the one in front, on the edge by the desktop
                    visible: task.front
                    x: root.rail && root.rail.inner === "left" ? 0 : parent.width - width
                    anchors.verticalCenter: parent.verticalCenter
                    width: 3; height: root.wide ? parent.height - 8 : 22
                    color: Theme.aeroBar ? "white" : Theme.accent
                }
                AppIcon {
                    id: icon
                    ink: Theme.barInk
                    width: root.wide ? 18 : 22; height: width
                    anchors.verticalCenter: parent.verticalCenter
                    x: root.wide ? 9 : Math.round((parent.width - width) / 2)
                    opacity: task.wins.length ? 1 : 0.55
                    source: Icons.resolve(task.one.entry ? task.one.entry.icon : "", task.one.cls)
                    fallbackText: task.name
                }
                Txt {
                    visible: root.wide
                    anchors.left: icon.right; anchors.leftMargin: 10; anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
                    text: task.title || task.name
                    color: task.front || Theme.aeroBar ? Theme.barInk : Theme.barDim; opacity: task.front || !Theme.aeroBar ? 1 : 0.85
                    elide: Text.ElideRight
                }
                Row {                                    // several windows of one application
                    visible: !root.wide && task.wins.length > 1
                    anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 2
                    spacing: 2
                    Repeater { model: Math.min(3, task.wins.length); Rectangle { width: 3; height: 2; color: Theme.barDim } }
                }
                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                    cursorShape: Qt.PointingHandCursor
                    onContainsMouseChanged: Ui.middleHover(mouse, containsMouse, () => { if (task.one.entry) AppStart.run(task.one.entry) })   // the compositor has the button
                    onClicked: ev => {
                        const e = task.one.entry, wins = task.wins
                        if (ev.button === Qt.RightButton) {
                            if (!wins.length) return
                            const at = task.mapToItem(null, root.rail && root.rail.inner === "left" ? 0 : task.width, 0)
                            const win = task.QsWindow.window, screen = win ? win.screen : null
                            const x = root.rail && root.rail.inner === "left" ? (screen ? screen.width : 0) - (win ? win.width - at.x : 0) - 232 : at.x + 16
                            Menus.open(Menus.windowMenu(wins.find(w => w.id === Windows.activeId) || wins[0]), x, at.y + Config.barMargin, screen)
                            return
                        }
                        if (ev.button === Qt.MiddleButton || !wins.length) { if (e) AppStart.run(e); return }
                        const i = wins.findIndex(w => w.id === Windows.activeId)
                        if (i < 0) Windows.activate(wins[0].id)
                        else if (wins.length > 1) Windows.activate(wins[(i + 1) % wins.length].id)
                        else Windows.minimize(wins[i].id)
                    }
                }
            }
        }
    }
}
