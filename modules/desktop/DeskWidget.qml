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
                       : root.kind === "graph" ? graph : root.kind === "note" ? note : null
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
        id: note
        Txt {
            text: root.model.text || ""
            wrapMode: Text.Wrap
            elide: Text.ElideRight
        }
    }
}
