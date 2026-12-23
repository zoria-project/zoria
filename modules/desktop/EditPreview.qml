// EditPreview.qml — a widget as it is now, small, on a tile of the edit mode's shelf (modules/desktop/EditShelf.qml).
import QtQuick
import Quickshell
import qs.config
import qs.services
import qs.components

Item {
    id: root
    property var tile: ({})
    readonly property string kind: tile.widget || ""
    SystemClock { id: now; precision: SystemClock.Minutes }
    readonly property var events: { Agenda.events; return Agenda.on(now.date).slice(0, 1).map(e => (e.allDay ? "" : Qt.formatTime(e.start, "HH:mm") + " ") + e.title) }
    readonly property var tasks: { Duties.tasks; return Duties.tasksOn(Qt.formatDate(now.date, "yyyy-MM-dd")).filter(t => !t.done).slice(0, 1).map(t => (t.at ? t.at + " " : "") + t.text) }
    Txt { visible: root.kind === "clock"; y: 4; text: Qt.formatTime(now.date, "HH:mm"); font.pixelSize: 32 }
    Row {
        visible: root.kind === "media"
        spacing: 10
        Rectangle {
            width: 50; height: 50; color: Theme.bgRaised
            Image { anchors.fill: parent; source: root.kind === "media" ? Media.art : ""; fillMode: Image.PreserveAspectCrop; asynchronous: true; sourceSize: Qt.size(100, 100) }
        }
        Column {
            width: root.width - 60; spacing: 2
            Txt { width: parent.width; text: Media.hasTrack ? Media.title : "nothing"; elide: Text.ElideRight }
            Txt { width: parent.width; text: Media.artist; color: Theme.fgDim; elide: Text.ElideRight }
        }
    }
    Sparkline { visible: root.kind === "graph"; width: root.width; height: 50; y: 4; values: SysMon.cpuHist; maxValue: 1; lineColor: Theme.fg }
    Column {
        visible: root.kind === "note"
        spacing: 7; y: 6
        Repeater { model: [120, 96, 108, 60]; Rectangle { required property int modelData; width: modelData; height: 3; color: Theme.fgDim } }
    }
    Column {
        visible: root.kind === "day"
        width: root.width; spacing: 2
        Txt { text: Qt.formatDate(now.date, "d ddd"); font.pixelSize: Theme.fontLarge; font.bold: true }
        Repeater { model: root.events.concat(root.tasks).slice(0, 2); Txt { required property string modelData; width: root.width; text: modelData; color: Theme.fgDim; elide: Text.ElideRight } }
    }
    Item {
        visible: root.kind === "sound"
        width: root.width; height: 40
        Rectangle { y: 18; width: parent.width; height: 4; color: Theme.lineDim }
        Rectangle { y: 18; width: parent.width * Math.min(1, Audio.muted ? 0 : Audio.volume); height: 4; color: Theme.fg }
    }
    Txt { visible: root.kind === "folder"; y: 4; text: Theme.g(0xF024B); font.pixelSize: 38 }
    Column {
        visible: root.kind === "system"
        spacing: 2
        Txt { text: "CPU " + Math.round(SysMon.cpu * 100) + "%" }
        Txt { text: "MEM " + Math.round(SysMon.mem * 100) + "%"; color: Theme.fgDim }
        Txt { text: "up " + SysMon.fmtUptime(SysMon.uptime); color: Theme.fgDim }
    }
}
