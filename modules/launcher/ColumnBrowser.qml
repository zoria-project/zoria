// ColumnBrowser.qml — the NEXTSTEP launcher (PRESETS 12.8): a column browser. The first column lists Applications, Windows, Files,
// Commands, Clipboard and Panels; choosing a row opens the next column to its right. A path line shows where you are, a shelf of
// favourites sits above the columns. Enter or a double-click starts the selected item; Left / Right move between columns.
// Commands, Clipboard and Panels are the prefixes > ; : handed to the launcher's own search.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

Item {
    id: root
    required property var launcher
    property var sel: [0, 0, 0]          // selected row in each column
    property int depth: 0                // the column that has the keyboard
    readonly property int colW: 160
    readonly property string home: Quickshell.env("HOME") || "/"

    readonly property var roots: [
        { label: "Applications", more: true }, { label: "Windows", more: true }, { label: "Files", more: true },
        { label: "Commands", prefix: ">" }, { label: "Clipboard", prefix: ";" }, { label: "Panels", prefix: ":" }]
    readonly property var places: [
        { label: "Home", path: "" }, { label: "Documents", path: "/Documents" }, { label: "Pictures", path: "/Pictures" },
        { label: "Music", path: "/Music" }, { label: "Videos", path: "/Videos" }, { label: "Downloads", path: "/Downloads" }]
    readonly property var windowList: Windows.windows.map(w => ({ label: String((w.id && w.id.title) || w.cls), win: w.id }))
    readonly property var categories: launcher.plasmaCategories.filter(c => c.label !== "ALL APPLICATIONS")
    function appsOf(label) { return label === "FAVORITES" ? launcher.pinnedApps : launcher.apps.filter(e => launcher.categoryFor(e) === label) }

    // the entries of column n given what is selected to its left
    function column(n) {
        if (n === 0) return roots
        const r = roots[sel[0]]
        if (n === 1) {
            if (sel[0] === 0) return categories.map(c => ({ label: String(c.label).charAt(0) + String(c.label).slice(1).toLowerCase(), cat: c.label, more: true }))
            if (sel[0] === 1) return windowList
            if (sel[0] === 2) return places
            return []
        }
        if (n === 2 && sel[0] === 0) {
            const c = categories[sel[1]]
            return c ? appsOf(c.label).map(a => ({ label: a.name, app: a })) : []
        }
        return []
    }
    readonly property var cols: [column(0), column(1), column(2)]
    readonly property string path: {
        const p = [roots[sel[0]].label]
        if (cols[1].length > 0 && cols[1][sel[1]]) p.push(cols[1][sel[1]].label)
        if (cols[2].length > 0 && depth >= 2 && cols[2][sel[2]]) p.push(cols[2][sel[2]].label)
        return p.join("  ▸  ")
    }

    // A click on Commands, Clipboard or Panels goes into its search at once; the arrow keys only pass over the row
    // (the search would take the keyboard, and the rows below could never be reached): Enter or Right goes in.
    function enter(i) { launcher.inputField.text = roots[i].prefix; launcher.inputField.forceActiveFocus() }
    function select(n, i, byKey) {
        const s = sel.slice()
        s[n] = i
        for (let k = n + 1; k < 3; ++k) s[k] = 0
        sel = s
        depth = Math.max(depth, n) === n ? n : depth
        if (n === 0 && roots[i].prefix && !byKey) { launcher.inputField.text = roots[i].prefix; launcher.inputField.forceActiveFocus() }
    }
    function activate(n, i) {
        if (n === 0 && roots[i] && roots[i].prefix) { enter(i); return }
        const e = cols[n][i]
        if (!e) return
        if (e.app) launcher.launchApp(e.app)
        else if (e.win) { Windows.activate(e.win); Ui.launcher = false }
        else if (e.path !== undefined) { Icons.openFolder(home + e.path); Ui.launcher = false }
        else if (e.more && n < 2) { depth = n + 1 }
    }
    // keys forwarded by the launcher's input line; true when handled
    function handle(key) {
        const n = depth
        if (key === Qt.Key_Down) { select(n, Math.min(cols[n].length - 1, sel[n] + 1), true); return true }
        if (key === Qt.Key_Up) { select(n, Math.max(0, sel[n] - 1), true); return true }
        if (key === Qt.Key_Right) { if (n === 0 && roots[sel[0]].prefix) enter(sel[0]); else if (n < 2 && cols[n + 1].length > 0) depth = n + 1; return true }
        if (key === Qt.Key_Left) { depth = Math.max(0, n - 1); return true }
        if (key === Qt.Key_Return || key === Qt.Key_Enter) { activate(n, sel[n]); return true }
        return false
    }
    onVisibleChanged: if (visible) { sel = [0, 0, 0]; depth = 0 }

    // ---- path line
    Rectangle {
        id: pathLine
        x: 0; y: 0; width: parent.width; height: 22
        color: Theme.bgAlt; border.width: 1; border.color: Theme.line
        Text { x: 8; anchors.verticalCenter: parent.verticalCenter; textFormat: Text.PlainText; text: root.path; color: Theme.fg
               font.family: Theme.font; font.pixelSize: Theme.fontNormal; elide: Text.ElideRight; width: parent.width - 16 }
    }
    // ---- shelf of favourites
    Rectangle {
        id: shelf
        x: 0; y: pathLine.height + 6; width: parent.width; height: 50
        color: Theme.bgRaised; border.width: 1; border.color: Theme.line
        Row {
            x: 6; anchors.verticalCenter: parent.verticalCenter; spacing: 6
            Repeater {
                model: root.launcher.pinnedApps
                Rectangle {
                    id: fav
                    required property var modelData
                    width: 40; height: 40; color: favMouse.pressed ? Qt.darker(Theme.bgRaised, 1.15) : "transparent"
                    border.width: 1; border.color: favMouse.containsMouse ? Theme.fg : "transparent"
                    AppIcon { anchors.centerIn: parent; width: 32; height: 32; source: root.launcher.iconPathFor(fav.modelData.icon)
                              fallbackText: fav.modelData.name; ink: Theme.fg }
                    MouseArea { id: favMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.launcher.launchApp(fav.modelData) }
                }
            }
        }
    }
    // ---- the columns
    Row {
        x: 0; y: shelf.y + shelf.height + 6; width: parent.width; height: parent.height - y
        spacing: 4
        Repeater {
            model: 3
            Rectangle {
                id: colFrame
                required property int index
                width: root.colW; height: parent.height
                visible: root.cols[index].length > 0
                color: Theme.bgAlt; border.width: 1; border.color: Theme.line
                clip: true
                ListView {
                    anchors.fill: parent; anchors.margins: 1
                    model: root.cols[colFrame.index]
                    currentIndex: root.sel[colFrame.index]
                    onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
                    delegate: Rectangle {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property bool on: index === root.sel[colFrame.index]
                        readonly property bool live: on && root.depth === colFrame.index
                        width: ListView.view.width; height: 26
                        color: live ? Theme.accent : on ? Theme.bgRaised : "transparent"
                        Text {
                            x: 8; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 30
                            textFormat: Text.PlainText
                            text: row.modelData.label; elide: Text.ElideRight
                            color: row.live ? Theme.onAccent : Theme.fg
                            font.family: Theme.font; font.pixelSize: Theme.fontNormal
                        }
                        Text { visible: !!row.modelData.more; anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter
                               text: "▸"; color: row.live ? Theme.onAccent : Theme.fgDim; font.pixelSize: Theme.fontNormal }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: { root.depth = colFrame.index; root.select(colFrame.index, row.index) }
                            onDoubleClicked: root.activate(colFrame.index, row.index)
                        }
                    }
                }
            }
        }
    }
}
