// EditShelf.qml — Edit Desktop: the shelf at the bottom, with everything that can be put on a panel or on the desktop, each
// shown as it is now. A tile is dragged to its place (EditGrab.qml carries it) or clicked, and it goes where there is room.
// Letters typed anywhere in the edit mode look for one here.
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

Box {
    id: root
    property color ink: Theme.accent
    property string search: ""
    signal lifted(var tile, var picture, real px, real py)      // a drag from here has begun
    signal carried(real px, real py)
    signal dropped()
    signal picked(var tile)                                     // a click
    readonly property bool busy: list.moving

    // widget: what it is on the desktop; block: on a panel or in the dock; bar: on the bar. say: words that find it too
    readonly property var all: {
        const out = [
            { key: "clock", label: "clock", widget: "clock", block: "clock", bar: "clock", say: "time hour date" },
            { key: "media", label: "what plays", widget: "media", block: "media", bar: "media", say: "music player tapedeck" },
            { key: "graph", label: "processor", widget: "graph", block: "cpu", bar: "cpu", say: "cpu load graph" },
            { key: "note", label: "notes", widget: "note", block: "panel:notes", say: "scribe text" },
            { key: "day", label: "the day", widget: "day", block: "panel:strata", say: "calendar tasks agenda today" },
            { key: "sound", label: "sound", widget: "sound", block: "vol", bar: "vol", say: "volume audio" },
            { key: "folder", label: "folder", widget: "folder", say: "files index home" }
        ]
        if (!Config.desktopHare) out.push({ key: "hare", label: "the rabbit", hare: true, say: "hare pet" })
        out.push({ key: "newpanel", label: "a panel", picto: "panel", fresh: "full", say: "bar strip add" },
                 { key: "newempty", label: "an empty panel", picto: "empty", fresh: "empty", say: "bar strip add" })
        if (!DeskWidgets.barShown && Config.barStyle !== "deskpanel") out.push({ key: "thebar", label: "the bar", picto: "panel", back: "bar", say: "panel" })
        if (!DeskWidgets.dockShown && Config.barStyle !== "deskpanel") out.push({ key: "thedock", label: "the dock", picto: "floating", at: "bottom", back: "dock", say: "panel applications" })
        out.push({ key: "launcher", label: "applications", block: "launcher", bar: "launcher", glyph: Theme.gApps, say: "launcher menu start" },
                 { key: "workspaces", label: "workspaces", block: "workspaces", bar: "workspaces", glyph: Theme.g(0xF0570), say: "desktops pager" },
                 { key: "overview", label: "all windows", bar: "overview", glyph: Theme.gOverview, say: "overview" },
                 { key: "apps", label: "pinned", block: "apps", glyph: Theme.g(0xF0403), say: "applications favourites" },
                 { key: "mem", label: "memory", block: "mem", bar: "mem", glyph: Theme.gMemory, value: Math.round(SysMon.mem * 100) + "%", say: "ram" },
                 { key: "net", label: "network", block: "net", bar: "net", glyph: Theme.gNetwork, value: Net.type === "ethernet" ? "Eth" : Net.online ? "Wi-Fi" : "off", say: "wifi internet" })
        if (SysMon.batPct >= 0) out.push({ key: "bat", label: "battery", block: "bat", bar: "bat", glyph: Theme.gBattery, value: SysMon.batPct + "%", say: "power" })
        if (SysMon.gpu >= 0) out.push({ key: "gpu", label: "graphics", bar: "gpu", glyph: Theme.gGpu, value: Math.round(SysMon.gpu * 100) + "%", say: "gpu card" })
        if (SysMon.temp > 0) out.push({ key: "temp", label: "heat", bar: "temp", glyph: Theme.gTemp, value: Math.round(SysMon.temp) + "°", say: "temperature" })
        if (Bt.available) out.push({ key: "bt", label: "bluetooth", bar: "bt", glyph: Theme.g(0xF00AF), say: "headphones" })
        out.push({ key: "control", label: "quick settings", block: "control", bar: "control", glyph: Theme.gControl, say: "control toggles" },
                 { key: "session", label: "leave", block: "session", bar: "session", glyph: Theme.gPower, say: "log out shut down restart power" },
                 { key: "tray", label: "tray", bar: "tray", glyph: Theme.g(0xF1294), say: "icons status" },
                 { key: "kbd", label: "keyboard", bar: "kbd", glyph: Theme.g(0xF030C), value: Kbd.current, say: "layout language" },
                 { key: "clip", label: "clipboard", bar: "clip", glyph: Theme.g(0xF0147), say: "copy paste" },
                 { key: "shot", label: "screenshot", bar: "shot", glyph: Theme.g(0xF0100), say: "picture camera record" },
                 { key: "nite", label: "night light", bar: "nite", glyph: Theme.g(0xF0594), say: "warm colours" },
                 { key: "system", label: "this machine", widget: "system", bar: "admin", glyph: Theme.gServer, say: "system info admin kernel" },
                 { key: "panels", label: "every panel", bar: "panels", glyph: Theme.g(0xF0572), say: "panels list" })
        for (const p of Panels.all) if (["notes", "strata", "windows"].indexOf(p.key) < 0 && !Panels.off(p.key))
            out.push({ key: "panel:" + p.key, label: p.label, block: "panel:" + p.key, glyph: Theme.g(p.glyph), say: p.alias + " " + (p.hint || "") + " " + p.desc })
        out.push({ key: "separator", label: "a line", block: "separator", glyph: "│", say: "separator" }, { key: "spacer", label: "a gap", block: "spacer", glyph: "↔", say: "spacer room" })
        for (const l of DeskWidgets.layouts) out.push({ key: "layout:" + l.key, label: l.label.toLowerCase(), layout: l.key, say: "layout " + l.desc })
        out.push({ key: "wallpaper", label: "wallpaper", wallpaper: true, glyph: Theme.g(0xF0E09), say: "picture background scrim living" })
        return out
    }
    readonly property var found: {
        const q = search.toLowerCase().split(" ").filter(x => x !== "")
        if (!q.length) return all
        const hit = all.filter(t => q.every(w => (t.label + " " + t.key + " " + (t.say || "")).toLowerCase().indexOf(w) >= 0))
        return hit.filter(t => t.label.toLowerCase().startsWith(q[0])).concat(hit.filter(t => !t.label.toLowerCase().startsWith(q[0])))
    }
    onSearchChanged: list.contentX = 0

    brackets: Config.surfaceStyle === "hud"
    color: Theme.surface
    height: 200
    MouseArea { anchors.fill: parent; onWheel: ev => list.wheel(ev) }

    component Key: Row {
        id: key
        property string name: ""
        property string what: ""
        signal clicked()
        spacing: 8
        Rectangle {
            width: cap.implicitWidth + 16; height: cap.implicitHeight + 6; radius: Math.min(Theme.radius, 6); color: keyTap.containsMouse ? Theme.fg : root.ink
            anchors.verticalCenter: parent.verticalCenter
            Txt { id: cap; anchors.centerIn: parent; text: key.name; color: Theme.onAccent; font.bold: true }
            MouseArea { id: keyTap; anchors.fill: parent; hoverEnabled: true; onClicked: key.clicked() }
        }
        Txt { text: key.what; color: Theme.fgDim; anchors.verticalCenter: parent.verticalCenter; MouseArea { anchors.fill: parent; onClicked: key.clicked() } }
    }
    Row {
        x: 20; y: 12; height: 24; spacing: 24
        Txt { text: "Drag one onto a panel or the desktop"; font.bold: true; anchors.verticalCenter: parent.verticalCenter }
        Txt { visible: root.search === ""; text: "type to find one"; color: Theme.fgDim; anchors.verticalCenter: parent.verticalCenter }
        Rectangle {
            visible: root.search !== ""; anchors.verticalCenter: parent.verticalCenter
            width: typed.implicitWidth + 18; height: typed.implicitHeight + 6; radius: Math.min(Theme.radius, 6); color: "transparent"; border.width: 1; border.color: root.ink
            Txt { id: typed; anchors.centerIn: parent; text: root.search + "▏"; font.bold: true }
        }
        Txt { visible: root.search !== ""; text: root.found.length ? root.found.length + " found, Enter puts the first" : "nothing by that name"; color: Theme.fgDim; anchors.verticalCenter: parent.verticalCenter }
    }
    Row {
        anchors.right: parent.right; anchors.rightMargin: 20; y: 12; height: 24; spacing: 24
        Key { name: "Ctrl+Z"; what: "undo"; opacity: DeskWidgets.history.length ? 1 : 0.4; onClicked: DeskWidgets.undo() }
        Key { name: "Esc"; what: "done"; onClicked: DeskWidgets.leave() }
    }
    ListView {
        id: list
        x: 20; y: 48; width: parent.width - 40; height: 118
        orientation: ListView.Horizontal; spacing: 12; clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: false                                      // a drag takes a tile; the wheel and the line below move the row
        model: root.found.length
        function wheel(ev) { const d = ev.angleDelta.x || ev.angleDelta.y; contentX = Math.max(0, Math.min(Math.max(0, contentWidth - width), contentX - d * 1.4)); ev.accepted = true }
        Behavior on contentX { enabled: !Config.reducedMotion && !scroll.pressed; NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        delegate: Item {
            id: cell
            required property int index
            readonly property var tile: root.found[index] || ({})
            width: 170; height: list.height
            Rectangle {
                id: card
                anchors.fill: parent
                color: tap.containsMouse ? Theme.bgRaised : Theme.bg
                border.width: 1; border.color: tap.containsMouse || (root.search !== "" && cell.index === 0) ? root.ink : Theme.lineDim
                radius: Math.min(Theme.radius, 8)
                // as it is on the desktop, made small; or its sign and what it says now
                Item {
                    x: 12; y: 10; width: parent.width - 24; height: 72; clip: true
                    Loader {
                        id: small
                        active: !!cell.tile.widget
                        sourceComponent: EditPreview { tile: cell.tile; width: 146; height: 72 }
                    }
                    EditPicto { visible: !!cell.tile.picto; kind: cell.tile.picto || "panel"; edge: cell.tile.at || "top"; width: 72; height: 46; y: 6; paper: card.color }
                    EditLayout { visible: !!cell.tile.layout; layout: cell.tile.layout || ""; width: 80; height: 50; y: 4 }
                    Image { visible: !!cell.tile.hare; source: Quickshell.shellPath("assets/app-icons/zoria-mark.svg"); width: 44; height: 44; y: 6; sourceSize: Qt.size(88, 88) }
                    Row {
                        visible: !cell.tile.widget && !!cell.tile.glyph
                        y: 10; spacing: 12
                        Txt { text: cell.tile.glyph || ""; font.pixelSize: 32; anchors.verticalCenter: parent.verticalCenter }
                        Txt { text: cell.tile.value || ""; font.pixelSize: Theme.fontLarge; anchors.verticalCenter: parent.verticalCenter }
                    }
                }
                Txt { x: 12; y: parent.height - height - 9; width: parent.width - 24; text: cell.tile.label || ""; color: Theme.fgDim; elide: Text.ElideRight }
            }
            Connections {
                target: DeskWidgets; enabled: root.visible
                function onPartAsked(name) { if (name === "tile " + cell.tile.key) { const p = cell.mapToItem(null, 0, 0); DeskWidgets.partAt = { x: p.x, y: p.y, w: cell.width, h: cell.height } } }
            }
            MouseArea {
                id: tap
                anchors.fill: parent; hoverEnabled: true; preventStealing: true
                cursorShape: cell.tile.layout || cell.tile.wallpaper ? Qt.PointingHandCursor : pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property point start
                property bool gone: false
                property var tile: null                         // the row may change while one of them is carried
                onPressed: ev => { start = Qt.point(ev.x, ev.y); gone = false; tile = cell.tile }
                onPositionChanged: ev => {
                    if (!pressed || tile.layout || tile.wallpaper) return
                    const p = mapToItem(root.parent, ev.x, ev.y)
                    if (!gone && Math.hypot(ev.x - start.x, ev.y - start.y) >= 6) {
                        gone = true
                        const t = tile
                        root.lifted(t, null, p.x, p.y)
                        card.grabToImage(r => root.lifted(t, r, -1, -1))
                    }
                    if (gone) root.carried(p.x, p.y)
                }
                onReleased: { if (gone) root.dropped(); else if (containsMouse) root.picked(tile) }
                onCanceled: if (gone) root.dropped()
                onWheel: ev => list.wheel(ev)
            }
        }
    }
    // where in the row this is
    Rectangle {
        id: rail
        visible: list.contentWidth > list.width
        x: list.x; y: 180; width: list.width; height: 4; color: Theme.lineDim
        Rectangle { height: parent.height; color: root.ink; width: Math.max(40, rail.width * list.width / Math.max(1, list.contentWidth)); x: (rail.width - width) * list.contentX / Math.max(1, list.contentWidth - list.width) }
        MouseArea {
            id: scroll
            anchors.fill: parent; anchors.margins: -8
            function to(x) { list.contentX = Math.max(0, Math.min(1, x / width)) * (list.contentWidth - list.width) }
            onPressed: ev => to(ev.x)
            onPositionChanged: ev => to(ev.x)
        }
    }
}
