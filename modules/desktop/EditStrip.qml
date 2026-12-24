// EditStrip.qml — Edit Desktop: what the selected panel does, as a row of small pictures beside it (EditPicto.qml), with a
// word under the one the pointer is on. What a drag does better (its edge, length, thickness, its blocks) is not here, and
// what is rarely wanted is one step further, in Settings.
import QtQuick
import qs.config
import qs.services
import qs.components

Item {
    id: root
    property string panelId: ""                  // "bar", "dock", "p1"
    property var target: null                    // where that panel is
    property color ink: Theme.accent
    readonly property var entry: panelId !== "" ? DeskWidgets.panel(panelId) : null
    readonly property string edge: entry ? entry.edge : "top"
    readonly property bool side: edge === "left" || edge === "right"
    readonly property string hides: panelId === "bar" ? Config.barVisibility : panelId === "dock" ? Config.dockVisibility
        : !entry ? "" : entry.hide === "autohide" ? "autohide" : entry.reserve ? "always" : "cover"
    readonly property var words: ({ always: "windows keep clear of it", autohide: "hides until you touch the edge", dodge: "gives way to windows",
        cover: "windows go under it", floating: "floats off the edge", pieces: "in pieces", narrow: "narrow: pictures", wide: "wide: with names", copy: "a copy of it across the screen",
        settings: "more in Settings", gone: "take it away: Ctrl+Z brings it back" })
    readonly property var buttons: {
        if (!entry) return []
        const out = (panelId === "bar" ? ["always", "autohide", "dodge"] : panelId === "dock" ? (edge === "right" ? [] : ["always", "autohide", "dodge", "cover"]) : ["always", "autohide", "cover"])
            .map(k => ({ key: k, on: hides === k }))
        if (out.length) out.push({ line: true })
        if (!(panelId === "dock" && edge === "right")) out.push({ key: "floating", on: !!entry.float })
        if (panelId === "bar") out.push({ key: "pieces", on: !!entry.pieces })
        if (panelId === "bar" && side) out.push({ line: true }, { key: "narrow", on: Config.barSideWidth < 120 }, { key: "wide", on: Config.barSideWidth >= 120 })
        out.push({ line: true })
        if (panelId !== "dock") out.push({ key: "copy", on: false })
        out.push({ key: "settings", glyph: 0xF0493, on: false })
        out.push({ line: true })
        out.push({ key: "gone", glyph: 0xF01B4, bad: true, on: false })
        return out.filter((b, i) => !b.line || (i > 0 && !out[i - 1].line))
    }
    readonly property int round: Math.min(Theme.radius, 10)
    property string over: ""
    property real overAt: 0                      // the middle of the picture the pointer is on
    property var others: []                       // where the other panels are: the pictures do not lie on them
    function press(key) {
        const e = entry
        if (!e) return
        if (["always", "autohide", "dodge", "cover"].indexOf(key) >= 0)
            DeskWidgets.setPanel(panelId, e.kind === "panel" ? { hide: key === "autohide" ? "autohide" : "never", reserve: key === "always" } : { hide: key })
        else if (key === "floating") DeskWidgets.setPanel(panelId, { float: !e.float })
        else if (key === "pieces") DeskWidgets.setPanel("bar", { pieces: !e.pieces })
        else if (key === "narrow" || key === "wide") DeskWidgets.setPanel("bar", { side: key === "wide" ? 216 : 0 })
        else if (key === "copy") DeskWidgets.copyPanel(panelId)
        else if (key === "gone") DeskWidgets.takeAway(panelId)
        else if (key === "settings") { DeskWidgets.leave(); Settings.openDomain(panelId === "dock" ? "DOCK" : "BAR") }
    }

    width: row.width + 24; height: 62
    // beside the panel, on the side of the desktop
    readonly property int away: 16
    readonly property rect at: {
        if (!target) return Qt.rect(0, 0, 0, 0)
        const w = width, h = height
        let x = edge === "left" ? target.x + target.w + away : edge === "right" ? target.x - w - away : Math.max(10, Math.min(parent.width - w - 10, target.x + target.w / 2 - w / 2))
        let y = edge === "top" ? target.y + target.h + away : edge === "bottom" ? target.y - h - away : Math.max(10, Math.min(parent.height - h - 60, target.y + target.h / 2 - h / 2))
        // past each panel that is in the way, nearest first
        const lie = others.filter(o => o !== target).sort((a, b) => edge === "bottom" ? b.y - a.y : edge === "top" ? a.y - b.y : edge === "left" ? a.x - b.x : b.x - a.x)
        for (const o of lie) {
            if (x >= o.x + o.w + 4 || x + w + 4 <= o.x || y >= o.y + o.h + 4 || y + h + 4 <= o.y) continue
            if (edge === "bottom") y = o.y - h - 8; else if (edge === "top") y = o.y + o.h + 8; else if (edge === "left") x = o.x + o.w + 8; else x = o.x - w - 8
        }
        return Qt.rect(Math.round(x), Math.round(y), w, h)
    }
    x: at.x; y: at.y
    Box { anchors.fill: parent; brackets: Config.surfaceStyle === "hud"; color: Theme.surface }
    // the word for it, outside the box: cut corners would cut it off (Box.qml)
    Rectangle {
        visible: root.over !== ""
        z: 5
        x: Math.max(4 - root.x, Math.min(root.parent.width - root.x - width - 4, root.overAt - width / 2))
        y: root.edge === "bottom" ? -height - 8 : root.height + 8
        radius: Math.min(root.round, 6)
        color: root.ink; width: say.implicitWidth + 18; height: say.implicitHeight + 8
        Txt { id: say; anchors.centerIn: parent; text: root.words[root.over] || ""; color: Theme.onAccent; font.bold: true }
    }
    onVisibleChanged: if (!visible) over = ""
    MouseArea { anchors.fill: parent }           // a click between the pictures is not one on the desktop
    Row {
        id: row
        x: 12; y: 1
        height: root.height - 2
        Repeater {
            model: root.buttons
            Item {
                id: one
                required property var modelData
                readonly property bool line: !!modelData.line
                readonly property bool hot: !line && tap.containsMouse
                width: line ? 17 : modelData.glyph ? 52 : 72; height: row.height
                Rectangle { visible: one.line; anchors.centerIn: parent; width: 1; height: 36; color: Theme.lineDim }
                Rectangle { visible: !one.line; anchors.fill: parent; anchors.margins: root.round > 0 ? 4 : 0; radius: root.round; color: one.modelData.on ? root.ink : one.hot ? Theme.bgRaised : "transparent" }
                EditPicto {
                    visible: !one.line && !one.modelData.glyph
                    anchors.centerIn: parent
                    kind: one.modelData.key || ""; edge: root.edge
                    ink: one.modelData.on ? Theme.onAccent : Theme.fg
                    paper: one.modelData.on ? root.ink : Theme.surface
                }
                Txt {
                    visible: !!one.modelData.glyph; anchors.centerIn: parent
                    text: one.modelData.glyph ? Theme.g(one.modelData.glyph) : ""; font.pixelSize: 22
                    color: one.modelData.bad ? Theme.critical : Theme.fg
                }
                Connections {
                    target: DeskWidgets; enabled: root.visible && !one.line
                    function onPartAsked(name) { if (name === "strip " + one.modelData.key) { const p = one.mapToItem(null, 0, 0); DeskWidgets.partAt = { x: p.x, y: p.y, w: one.width, h: one.height } } }
                }
                MouseArea {
                    id: tap
                    anchors.fill: parent; enabled: !one.line; hoverEnabled: true
                    onContainsMouseChanged: {
                        if (containsMouse) { root.overAt = row.x + one.x + one.width / 2; root.over = one.modelData.key }
                        else if (root.over === one.modelData.key) root.over = ""
                    }
                    onClicked: root.press(one.modelData.key)
                }
            }
        }
    }
}
