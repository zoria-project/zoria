// TaskStrip.qml — compact pinned + running applications for the integrated bottom panel.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

TaskViewport {
    id: root
    implicitHeight: Config.barHeight
    // With a separate dock the launchers live there: the strip then lists open windows only (Config.panelTaskPins off).
    property bool showPins: true
    taskCount: keysModel.count
    iconSize: Config.taskIcons ? Config.panelIconSize : 0
    labelSize: Theme.fontSmall
    wantLabels: Config.taskNames
    keepNames: !adaptive || !Config.taskIcons
    contentWidth: tasks.implicitWidth

    function matchKeys(id, entry) {
        const keys = [id.toLowerCase(), id.split(".").pop().toLowerCase()]
        if (entry && entry.command && entry.command.length > 0)
            keys.push(String(entry.command[0]).split("/").pop().toLowerCase())
        return keys
    }
    readonly property var groupMap: {
        DesktopEntries.applications.values
        const map = {}, used = {}, wins = Windows.dockWindows
        for (const id of (showPins ? Pins.current : [])) {
            const entry = DesktopEntries.byId(id)
            if (!entry) continue
            const keys = matchKeys(id, entry)
            const ws = wins.filter(w => keys.indexOf(w.cls) >= 0)
            for (const w of ws) used[w.id] = true
            map[id] = { key: id, entry: entry, pinned: true, windows: ws }
        }
        const seen = {}
        if (root.adaptive || Config.dockRunning || !showPins) for (const w of wins) {
            if (used[w.id]) continue
            if (!Config.panelTaskGroup) {                 // one button per window, as on a classic panel: its title is the label
                seen[w.cls] = (seen[w.cls] || 0) + 1
                const key = w.cls + "\u0001" + seen[w.cls]
                map[key] = { key: key, entry: DesktopEntries.byId(w.cls) || DesktopEntries.heuristicLookup(w.cls), pinned: false, windows: [w], single: true }
                continue
            }
            if (!map[w.cls]) map[w.cls] = { key: w.cls,
                entry: DesktopEntries.byId(w.cls) || DesktopEntries.heuristicLookup(w.cls),
                pinned: false, windows: [] }
            map[w.cls].windows.push(w)
        }
        return map
    }
    ListModel { id: keysModel }
    property var keys: []
    function syncKeys() {
        const pinned = Pins.current.filter(k => groupMap[k] !== undefined && groupMap[k].pinned)
        const running = Object.keys(groupMap).filter(k => !groupMap[k].pinned)
        const next = pinned.concat(running)
        if (next.join("\n") === keys.join("\n")) return
        keys = next
        for (let i = keysModel.count - 1; i >= 0; i--) {
            if (next.indexOf(keysModel.get(i).key) < 0) keysModel.remove(i)
        }
        for (let i = 0; i < next.length; i++) {
            const k = next[i]
            let at = -1
            for (let j = i; j < keysModel.count; j++) {
                if (keysModel.get(j).key === k) { at = j; break }
            }
            if (at === i) continue
            if (at > i) keysModel.move(at, i, 1)
            else keysModel.insert(i, { key: k })
        }
    }
    onGroupMapChanged: syncKeys()
    Component.onCompleted: syncKeys()

    function iconOf(name) {
        return Icons.resolve(name, "")
    }
    function iconFor(entry, cls) {
        return Icons.resolve(entry ? entry.icon : "", cls)
    }

    JumpList { id: jump; barWindow: QsWindow.window }

    Row {
        id: tasks
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        height: parent.height
        spacing: root.gap

        Repeater {
            model: keysModel
            Rectangle {
                id: task
                required property string key
                readonly property string modelData: key
                readonly property var group: root.groupMap[modelData] || null
                readonly property var entry: group ? group.entry : null
                readonly property var wins: group ? group.windows : []
                readonly property bool single: !!(group && group.single)
                readonly property string title: single && wins.length > 0 ? String((wins[0].id && wins[0].id.title) || "") : ""
                readonly property bool running: wins.length > 0
                readonly property bool focused: wins.some(w => w.id === Windows.activeId)
                readonly property bool slabKeycap: root.adaptive && !Theme.aeroBar
                // label.width comes from TextMetrics; the implicitWidth of an eliding Text loops back into this width
                readonly property int normalWidth: root.labels ? Math.max(86, Math.min(root.iconSize, height - 6) + labelWidth + 18)
                    : Theme.aeroBar ? Math.round(Config.panelIconSize * 1.5) : Config.panelIconSize + (Config.barStyle === "taskbar" ? 22 : 8)
                readonly property int labelWidth: Math.min(single ? 170 : 110, Math.ceil(labelMetrics.advanceWidth))
                width: root.tileWidth(normalWidth)
                Accessible.name: label.text
                height: Math.min(parent.height - 4, Config.panelIconSize + 8)
                anchors.verticalCenter: parent.verticalCenter
                radius: Theme.tonal ? 12 : Math.min(6, Theme.radius)
                color: Theme.aeroBar ? "transparent"
                    : Theme.tonal ? (mouse.pressed ? Theme.pressLayer : focused ? Theme.alpha(Theme.fg, 0.1) : mouse.containsMouse ? Theme.hoverLayer : "transparent")
                    : slabKeycap ? (mouse.pressed ? Theme.bg : focused ? Theme.bgRaised : mouse.containsMouse ? Theme.bgAlt : running ? Qt.alpha(Theme.bgAlt, 0.85) : "transparent")
                    : Theme.keyBar ? (focused || mouse.pressed ? Qt.darker(Theme.bgRaised, 1.06) : Theme.bgRaised)
                    : focused ? Theme.bgRaised : (mouse.containsMouse ? Theme.bgAlt : "transparent")
                Behavior on color { enabled: Theme.tonal; ColorAnimation { duration: 120 } }
                border.width: Theme.keyBar ? 0 : slabKeycap ? (running || mouse.containsMouse ? 1 : 0) : (focused && !Theme.aeroBar && !Theme.tonal ? 1 : 0)
                border.color: focused ? Theme.accent : Theme.lineDim

                // the bevelled taskbar: a raised key, pressed in while its window is in front or the button is down
                MotifBevel { visible: Theme.keyBar; anchors.fill: parent; sunken: task.focused || mouse.pressed; base: task.color }

                // Sculpted workstation keycap edge + classic accent indicator strip (ATTACHE / SLAB)
                Rectangle {
                    visible: task.slabKeycap && (task.running || mouse.containsMouse)
                    anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                    anchors.margins: 1
                    height: 1
                    color: mouse.pressed ? Theme.bevelDark : Theme.bevelLight
                }
                Rectangle {
                    visible: task.slabKeycap && task.running
                    anchors.bottom: parent.bottom; anchors.left: parent.left; anchors.right: parent.right
                    anchors.leftMargin: task.focused ? 1 : Math.round(parent.width * 0.28)
                    anchors.rightMargin: task.focused ? 1 : Math.round(parent.width * 0.28)
                    anchors.bottomMargin: 1
                    height: task.focused ? 2 : 1
                    color: task.focused ? Theme.accent : Theme.fgDim
                }

                // Glass tile and pointer-following glow tinted by the icon's own colour.
                GlowIcon {
                    visible: Theme.aeroBar
                    anchors.fill: parent
                    passive: true
                    hovered: mouse.containsMouse
                    pointerX: mouse.mouseX
                    running: task.running
                    focused: task.focused
                    sample: icon.source
                }
                Rectangle {
                    visible: Config.surfaceStyle === "glass" && !Theme.aeroBar && (task.focused || mouse.containsMouse)
                    anchors.fill: parent; anchors.margins: 1
                    radius: Math.max(0, task.radius - 1)
                    color: Qt.alpha(Config.aeroGlowTint, mouse.containsMouse ? 0.24 : 0.14)
                    border.width: 1
                    border.color: Qt.alpha(Config.aeroGlowTint, 0.65)
                }

                Row {
                    anchors.centerIn: parent
                    spacing: 5
                    AppIcon {
                        ink: Theme.barInk
                        id: icon
                        visible: Config.taskIcons
                        width: !Config.taskIcons ? 0 : Math.max(1, Math.min(root.fittedIconSize, task.height - 6, task.width - 6))
                        height: width
                        source: Config.taskIcons ? root.iconFor(task.entry, task.modelData.split("\u0001")[0]) : ""
                        fallbackText: task.entry ? task.entry.name : task.modelData.split("\u0001")[0]
                    }
                    TextMetrics {
                        id: labelMetrics
                        font: label.font
                        text: label.text
                    }
                    Txt {
                        id: label
                        visible: root.labels
                        width: visible ? Math.max(0, Math.min(task.labelWidth, task.width - icon.width - 18)) : 0
                        anchors.verticalCenter: parent.verticalCenter
                        text: task.title !== "" ? task.title : task.entry ? task.entry.name : task.modelData.split("\u0001")[0]
                        color: task.focused || Theme.keyBar ? Theme.barInk : Theme.barDim
                        font.pixelSize: Theme.keyBar || root.adaptive ? Theme.fontSmall : 10
                        font.bold: Theme.keyBar && task.focused
                        elide: Text.ElideRight
                    }
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 1
                    spacing: 2
                    Repeater {
                        model: Math.min(3, task.wins.length)
                        Rectangle {
                            required property int index
                            readonly property bool front: task.wins[index] && task.wins[index].id === Windows.activeId
                            // tonal: the window in front is a short accent bar, the others small dots
                            width: Theme.tonal && front ? 12 : Theme.tonal ? 4 : 3
                            height: Theme.tonal ? 3 : 3; radius: 2
                            color: Theme.tonal ? (front ? Theme.accent : Theme.alpha(Theme.fg, 0.45)) : front ? Theme.amber : Theme.fgDim
                            Behavior on width { enabled: Theme.tonal && !Config.reducedMotion; NumberAnimation { duration: 160 } }
                        }
                    }
                }
                MouseArea {
                    id: mouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                    onContainsMouseChanged: Ui.middleHover(mouse, containsMouse, () => { if (task.entry) AppStart.run(task.entry) })   // the compositor has the button
                    cursorShape: Qt.PointingHandCursor
                    onClicked: ev => {
                        if (ev.button === Qt.RightButton) {
                            if (!Theme.aeroBar && task.running) {             // the window menu of a classic task button
                                const at = task.mapToItem(null, 0, task.height)
                                Menus.open(Menus.windowMenu(task.wins.find(w => w.id === Windows.activeId) || task.wins[0]),
                                           at.x + Config.barMargin, Config.barPosition === "bottom" ? 100000 : at.y + Config.barMargin, QsWindow.window ? QsWindow.window.screen : null)
                                return
                            }
                            if (Theme.aeroBar && Config.jumpLists) { jump.entry = task.entry; jump.appKey = task.modelData.split("\u0001")[0]; jump.wins = task.wins; jump.anchorItem = task; jump.open() }
                            return
                        }
                        if (ev.button === Qt.MiddleButton && task.entry) { AppStart.run(task.entry); return }
                        if (!task.running) { if (task.entry) AppStart.run(task.entry); return }
                        const i = task.wins.findIndex(w => w.id === Windows.activeId)
                        if (i < 0) Windows.activate(task.wins[0].id)
                        else if (task.wins.length > 1) Windows.activate(task.wins[(i + 1) % task.wins.length].id)
                        else Windows.minimize(task.wins[i].id)
                    }
                }
            }
        }
        Repeater {
            model: Theme.aeroBar ? Panels.list.filter(p => !p.external && Panels.isOpen(p.key)) : []
            Btn {
                required property var modelData
                anchors.verticalCenter: parent.verticalCenter
                width: 120
                height: Math.min(parent.height - 4, 38)
                label: Panels.label(modelData.key)
                active: !Panels.minimized[modelData.key]
                onClicked: Panels.setOpen(modelData.key, true)
            }
        }
    }
}
