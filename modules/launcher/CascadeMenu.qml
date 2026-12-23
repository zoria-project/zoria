// CascadeMenu.qml — the plain start menu (launcher style "cascade"; KILN, the user 2026-12-10: "a simpler launcher, very
// simple indeed"). One narrow box of rows above the start key: About, the kinds of programs (each opens a second box
// beside it with its programs), then Looks (the presets), Settings, Help, Run… and Exit…. No search field, no path
// line, no shelf. A letter typed goes to the ordinary search (Launcher.qml shows its field then); Run… opens it empty.
// Keys: Up and Down, Right or Enter into a kind, Left back, Enter starts, Escape closes.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

Item {
    id: root
    required property var launcher
    readonly property int rowH: Theme.px(24)
    readonly property int menuW: Theme.px(190)
    readonly property int subW: Theme.px(220)
    property int at: 0                              // the row under the bar in the first box
    property int open: -1                           // the row whose second box is shown
    property int subAt: -1                          // the row under the bar in the second box (-1: the bar is in the first)

    readonly property var kinds: launcher.plasmaCategories.filter(c => c.label !== "ALL APPLICATIONS" && c.label !== "FAVORITES" && c.count > 0)
    function nice(label) { return String(label).charAt(0) + String(label).slice(1).toLowerCase() }
    readonly property var rows: [{ label: "About ZORIA", glyph: 0xF02FD, run: () => { Ui.launcher = false; Panels.setOpen("cfg", true) } }, null]
        .concat(kinds.map(c => ({ label: nice(c.label), kind: c.label, more: true })))
        .concat([null,
            { label: "Looks", glyph: 0xF03D8, looks: true, more: true },
            { label: "Settings", glyph: 0xF0493, run: () => { Ui.launcher = false; Panels.setOpen("cfg", true) } },
            null,
            { label: "Help", glyph: 0xF02D7, run: () => { Ui.launcher = false; Shortcuts.run("ui:help") } },
            { label: "Run…", glyph: 0xF018D, run: () => root.launcher.typeFromMenu("") },
            null,
            { label: "Exit…", glyph: 0xF0425, run: () => { Ui.launcher = false; Shortcuts.run("ui:session") } }])
    readonly property var sub: {
        const r = rows[open]
        if (!r) return []
        if (r.looks) return Settings.presets.filter(p => !p.custom).map(p => ({ label: p.name, on: p.name === Config.presetName, run: () => { Ui.launcher = false; Settings.applyPreset(p) } }))
        return launcher.apps.filter(e => launcher.categoryFor(e) === r.kind).map(e => ({ label: e.name, entry: e, run: () => root.launcher.launchApp(e) }))
    }
    readonly property int boxH: rows.reduce((n, r) => n + (r ? rowH : 7), 0) + 2 * edge
    readonly property int edge: Math.max(1, Config.bevelDepth) + 2
    width: menuW + (open >= 0 ? subW + 2 : 0)
    height: Math.max(boxH, subBox.visible ? subBox.height : 0)

    readonly property bool down: Config.barPosition === "top"

    function reset() { at = 0; open = -1; subAt = -1; forceActiveFocus() }
    function step(by) {
        if (subAt >= 0) { subAt = Math.max(0, Math.min(sub.length - 1, subAt + by)); subList.positionViewAtIndex(subAt, ListView.Contain); return }
        let i = at
        for (;;) { i += by; if (i < 0 || i >= rows.length) return; if (rows[i]) break }
        at = i
        open = rows[i].more ? i : -1
    }
    function enter() {
        if (subAt >= 0) { if (sub[subAt]) sub[subAt].run(); return }
        const r = rows[at]
        if (!r) return
        if (r.more) { open = at; if (sub.length > 0) subAt = 0 }
        else r.run()
    }
    Keys.onPressed: ev => {
        if (ev.key === Qt.Key_Down) step(1)
        else if (ev.key === Qt.Key_Up) step(-1)
        else if (ev.key === Qt.Key_Right || ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) { if (ev.key === Qt.Key_Right && subAt >= 0) return; enter() }
        else if (ev.key === Qt.Key_Left) { if (subAt >= 0) subAt = -1 }
        else if (ev.key === Qt.Key_Escape) { if (subAt >= 0) subAt = -1; else Ui.launcher = false }
        else if (ev.text.length === 1 && ev.text >= " " && !(ev.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) root.launcher.typeFromMenu(ev.text)
        else return
        ev.accepted = true
    }

    // one box: the surface with its bevel (or a plain frame on a look without bevels)
    component MenuBox: Rectangle {
        color: Theme.surface
        border.width: Config.surfaceStyle === "bevel" ? 0 : 1
        border.color: Theme.line
        MotifBevel { visible: Config.surfaceStyle === "bevel"; anchors.fill: parent; base: Theme.bgRaised }
        MouseArea { anchors.fill: parent }           // a click inside is not a click away
    }

    MenuBox {
        id: mainBox
        y: root.down ? 0 : root.height - height          // under a bar at the top the menu hangs, elsewhere it stands
        width: root.menuW
        height: root.boxH
        Column {
            x: root.edge; y: root.edge
            width: parent.width - 2 * root.edge
            Repeater {
                model: root.rows
                Item {
                    id: line
                    required property var modelData
                    required property int index
                    readonly property bool here: root.at === index && modelData !== null
                    width: parent.width
                    height: modelData ? root.rowH : 7
                    Rectangle { visible: !line.modelData; anchors.centerIn: parent; width: parent.width - 6; height: 1; color: Theme.lineDim }
                    Rectangle { visible: line.here; anchors.fill: parent; color: Theme.accent }
                    AppIcon {
                        visible: !!line.modelData && !!line.modelData.kind
                        x: 5; anchors.verticalCenter: parent.verticalCenter
                        width: 16; height: 16
                        source: line.modelData && line.modelData.kind ? Icons.resolve("applications-" + String(line.modelData.kind).toLowerCase(), "") : ""
                        fallbackText: line.modelData ? line.modelData.label : ""
                    }
                    Text {
                        visible: !!line.modelData && !line.modelData.kind
                        x: 5; width: 16; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter
                        text: line.modelData && line.modelData.glyph ? Theme.g(line.modelData.glyph) : ""
                        color: line.here ? Theme.onAccent : Theme.fgDim
                        font.family: Theme.font; font.pixelSize: Theme.fontSmall + 1
                    }
                    Text {
                        visible: !!line.modelData
                        x: 28; anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 44
                        textFormat: Text.PlainText
                        text: line.modelData ? line.modelData.label : ""
                        color: line.here ? Theme.onAccent : Theme.fg
                        font.family: Theme.font; font.pixelSize: Theme.fontSmall
                        font.bold: line.index === 0
                        elide: Text.ElideRight
                    }
                    Text {
                        font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        visible: !!line.modelData && !!line.modelData.more
                        anchors.right: parent.right; anchors.rightMargin: 5; anchors.verticalCenter: parent.verticalCenter
                        text: "▸"; color: line.here ? Theme.onAccent : Theme.fg; font.pixelSize: Theme.fontSmall - 1
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: !!line.modelData
                        hoverEnabled: true
                        onEntered: { root.at = line.index; root.subAt = -1; root.open = line.modelData.more ? line.index : -1 }
                        onClicked: { root.at = line.index; if (!line.modelData.more) line.modelData.run() }
                    }
                }
            }
        }
    }

    MenuBox {                                       // the second box: the programs of the kind under the bar
        id: subBox
        visible: root.open >= 0
        x: root.menuW + 2
        // it stands beside its row where there is room, and never taller than the screen has above the panel
        readonly property real want: Math.min(root.sub.length, 22) * root.rowH + 2 * root.edge
        readonly property real rowBottom: {
            let y = root.edge
            for (let i = 0; i <= root.open && i < root.rows.length; i++) y += root.rows[i] ? root.rowH : 7
            return root.boxH - y
        }
        y: root.down ? Math.max(0, Math.min(root.boxH - rowBottom - root.rowH - root.edge, root.boxH - Math.min(want, root.boxH)))
            : root.height - height - Math.max(0, Math.min(rowBottom, root.boxH - Math.min(want, root.boxH)))
        width: root.subW
        height: Math.max(root.rowH + 2 * root.edge, want)
        ListView {
            id: subList
            x: root.edge; y: root.edge
            width: parent.width - 2 * root.edge
            height: parent.height - 2 * root.edge
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.sub
            delegate: Item {
                id: item
                required property var modelData
                required property int index
                readonly property bool here: root.subAt === index
                width: ListView.view.width
                height: root.rowH
                Rectangle { visible: item.here; anchors.fill: parent; color: Theme.accent }
                AppIcon {
                    visible: !!item.modelData.entry
                    x: 5; anchors.verticalCenter: parent.verticalCenter
                    width: 16; height: 16
                    source: item.modelData.entry ? Icons.resolve(item.modelData.entry.icon, String(item.modelData.entry.id)) : ""
                    fallbackText: item.modelData.label
                }
                Text {
                    visible: !item.modelData.entry
                    x: 5; width: 16; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter
                    text: item.modelData.on ? "●" : "○"
                    color: item.here ? Theme.onAccent : Theme.fgDim; font.pixelSize: Theme.fontSmall - 2
                }
                Text {
                    x: 28; anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 34
                    textFormat: Text.PlainText
                    text: item.modelData.label
                    color: item.here ? Theme.onAccent : Theme.fg
                    font.family: Theme.font; font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                }
                MouseArea {
                    id: itemMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onEntered: root.subAt = item.index
                    onClicked: ev => {
                        if (ev.button === Qt.RightButton && item.modelData.entry) root.launcher.appMenuAt(item.modelData.entry, itemMouse, ev)
                        else if (ev.button === Qt.LeftButton) item.modelData.run()
                    }
                }
            }
        }
    }
}
