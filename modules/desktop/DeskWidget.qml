// DeskWidget.qml — one widget on the desktop (services/DeskWidgets.qml): its box and what it shows. The same item is
// drawn in its own window on the desktop (DeskWidgetWindow.qml) and on the edit overlay (DesktopEditor.qml); while
// editing it takes no clicks of its own (live: false), so a press moves it instead of pausing the music.
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config
import qs.services
import qs.components

Rectangle {
    id: root
    property var model: ({})
    property bool live: true
    readonly property string kind: model.kind || ""
    readonly property int pad: Math.max(10, Math.min(18, Math.round(Math.min(width, height) / 10)))

    radius: Math.max(Theme.radius, 6)
    color: Theme.surface
    border.width: 1
    border.color: Theme.lineDim
    clip: true

    Loader {
        anchors.fill: parent
        anchors.margins: root.pad
        sourceComponent: root.kind === "clock" ? clock : root.kind === "system" ? system : root.kind === "media" ? media
                       : root.kind === "graph" ? graph : root.kind === "note" ? note
                       : root.kind === "day" ? day : root.kind === "sound" ? sound : root.kind === "folder" ? folder : null
    }

    Component {
        id: clock
        Item {
            SystemClock { id: now; precision: Config.clockFormat.indexOf("ss") >= 0 ? SystemClock.Seconds : SystemClock.Minutes }
            Txt {
                id: hour
                width: parent.width
                text: Qt.formatTime(now.date, Config.clockFormat || "HH:mm")
                font.pixelSize: Math.max(18, Math.min(parent.height * 0.55, parent.width / Math.max(3, text.length) * 1.6))
                font.bold: true
                color: Theme.accentInk
                elide: Text.ElideRight
            }
            Txt {
                anchors.top: hour.bottom
                width: parent.width
                text: Qt.formatDate(now.date, "dddd, d MMMM")
                color: Theme.fgDim
                elide: Text.ElideRight
            }
        }
    }

    Component {
        id: system
        Column {
            spacing: 4
            FileView { id: osRelease; path: "/etc/os-release"; blockLoading: true; printErrors: false }
            FileView { id: kernel; path: "/proc/sys/kernel/osrelease"; blockLoading: true; printErrors: false }
            FileView { id: host; path: "/proc/sys/kernel/hostname"; blockLoading: true; printErrors: false }
            readonly property string os: { const m = /^PRETTY_NAME="?([^"\n]*)"?/m.exec(osRelease.text()); return m ? m[1] : "Linux" }
            readonly property var rows: [
                ["OS", os], ["Host", host.text().trim()], ["Kernel", kernel.text().trim()],
                ["Uptime", SysMon.fmtUptime(SysMon.uptime)],
                ["CPU", Math.round(SysMon.cpu * 100) + " %"],
                ["Memory", SysMon.fmtBytes(SysMon.memUsed) + " / " + SysMon.fmtBytes(SysMon.memTotal)],
                ["Disk", SysMon.fmtBytes(SysMon.diskUsed) + " / " + SysMon.fmtBytes(SysMon.diskTotal)]
            ]
            Repeater {
                model: parent.rows
                Row {
                    required property var modelData
                    spacing: 10
                    Txt { width: 70; text: modelData[0]; color: Theme.accentInk }
                    Txt { width: root.width - 2 * root.pad - 80; text: modelData[1]; elide: Text.ElideRight }
                }
            }
        }
    }

    Component {
        id: media
        Row {
            spacing: 12
            Rectangle {
                id: cover
                width: Math.min(parent.height, parent.width * 0.4); height: width
                color: Theme.bgRaised
                radius: Math.max(0, Theme.radius - 2)
                Image { anchors.fill: parent; source: Media.art; fillMode: Image.PreserveAspectCrop; asynchronous: true; sourceSize.width: width; sourceSize.height: height }
            }
            Column {
                width: parent.width - cover.width - 12
                spacing: 4
                Txt { text: "TAPEDECK"; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                Txt { width: parent.width; text: Media.hasTrack ? Media.title : "Nothing playing"; font.bold: true; elide: Text.ElideRight }
                Txt { width: parent.width; text: Media.artist; color: Theme.fgDim; elide: Text.ElideRight; visible: text !== "" }
                Row {
                    spacing: 6
                    visible: Media.hasPlayer
                    Repeater {
                        model: [["⏮", () => Media.previous()], [Media.playing ? "⏸" : "▶", () => Media.toggle()], ["⏭", () => Media.next()]]
                        Rectangle {
                            required property var modelData
                            width: 30; height: 26; radius: 4
                            color: tap.containsMouse ? Theme.bgRaised : "transparent"
                            Txt { anchors.centerIn: parent; text: modelData[0]; color: Theme.accentInk }
                            MouseArea { id: tap; anchors.fill: parent; enabled: root.live; hoverEnabled: true; onClicked: modelData[1]() }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: graph
        Column {
            spacing: 4
            Row {
                spacing: 14
                Txt { text: "CPU " + Math.round(SysMon.cpu * 100) + "%"; color: Theme.accentInk }
                Txt { text: "MEM " + Math.round(SysMon.mem * 100) + "%"; color: Theme.fgDim }
            }
            Item {
                width: parent.width; height: parent.height - 24
                Sparkline { anchors.fill: parent; values: SysMon.cpuHist; maxValue: 1; lineColor: Theme.accent }
                Sparkline { anchors.fill: parent; values: SysMon.memHist; maxValue: 1; lineColor: Theme.fgDim }
            }
        }
    }

    Component {
        id: day
        Column {
            id: dayCol
            spacing: 4
            SystemClock { id: dayNow; precision: SystemClock.Minutes }
            readonly property var rows: {
                Agenda.events; Duties.tasks
                return Agenda.on(dayNow.date).map(e => [e.allDay ? "" : Qt.formatTime(e.start, "HH:mm"), e.title, false])
                    .concat(Duties.tasksOn(Qt.formatDate(dayNow.date, "yyyy-MM-dd")).map(t => [t.at || "", t.text, !!t.done]))
                    .sort((a, b) => a[0] < b[0] ? -1 : a[0] > b[0] ? 1 : 0)
            }
            Component.onCompleted: Agenda.refreshSoon()
            Txt { width: parent.width; text: Qt.formatDate(dayNow.date, "dddd, d MMMM"); color: Theme.accentInk; font.bold: true; elide: Text.ElideRight }
            Txt { visible: dayCol.rows.length === 0; text: "nothing planned"; color: Theme.fgDim }
            Repeater {
                model: dayCol.rows.slice(0, Math.max(1, Math.floor((root.height - 2 * root.pad) / (Theme.fontNormal + 10)) - 1))
                Row {
                    required property var modelData
                    spacing: 10
                    Txt { width: 48; text: modelData[0]; color: Theme.fgDim }
                    Txt { width: dayCol.width - 58; text: modelData[1]; elide: Text.ElideRight; color: modelData[2] ? Theme.fgFaint : Theme.fg; font.strikeout: modelData[2] }
                }
            }
        }
    }

    Component {
        id: sound
        Item {
            Row {
                id: soundRow
                width: parent.width
                Txt { width: parent.width - 60; text: Audio.muted ? "muted" : "Sound"; color: Theme.fgDim }
                Txt { width: 60; horizontalAlignment: Text.AlignRight; text: Math.round(Audio.volume * 100) + "%"; font.bold: true }
            }
            Rectangle {
                id: track
                anchors.bottom: parent.bottom; anchors.bottomMargin: 6
                width: parent.width; height: 6; color: Theme.lineDim; radius: Theme.radius > 0 ? 3 : 0
                Rectangle { width: parent.width * Math.min(1, Audio.muted ? 0 : Audio.volume); height: parent.height; radius: parent.radius; color: Theme.accentInk }
            }
            MouseArea {
                anchors.fill: parent; enabled: root.live
                onPressed: ev => Audio.setVolume(Math.max(0, Math.min(1, ev.x / width)))
                onPositionChanged: ev => Audio.setVolume(Math.max(0, Math.min(1, ev.x / width)))
                onWheel: ev => Audio.step(ev.angleDelta.y > 0 ? 0.05 : -0.05)
            }
        }
    }

    Component {
        id: folder
        Item {
            readonly property string path: String(root.model.text || "~").trim().replace(/^~(?=\/|$)/, Quickshell.env("HOME") || "/")
            Txt { id: sign; anchors.horizontalCenter: parent.horizontalCenter; text: Theme.g(0xF024B); color: Theme.accentInk; font.pixelSize: Math.max(24, parent.height - Theme.fontNormal - 14) }
            Txt { anchors.bottom: parent.bottom; width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideMiddle; text: String(root.model.text || "~").trim() === "~" ? "Home" : parent.path.split("/").filter(x => x).pop() || "/" }
            MouseArea { anchors.fill: parent; enabled: root.live; cursorShape: Qt.PointingHandCursor; onClicked: Icons.openFolder(parent.path) }
        }
    }

    Component {
        id: note
        Txt {
            text: root.model.text || ""
            wrapMode: Text.Wrap
            elide: Text.ElideRight
        }
    }
}
