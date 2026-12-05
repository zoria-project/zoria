// DownloadsPanel.qml — paste a link, pick video/audio/file (or auto), watch the queue.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

FloatingPanel {
    id: root
    key: "dl"
    defaultWidth: 620
    defaultHeight: 520
    minWidth: 440
    minHeight: 280
    subtitle: "~/" + Config.downloadDir + "  ·  " + (Downloads.tools.filter(t => t !== "ffmpeg").join(" · ") || "no downloaders found")
        + (Downloads.runningCount ? "  ·  " + Downloads.runningCount + " running" : "")

    property string mode: "auto"

    function submit() {
        if (Downloads.add(urlField.text, mode)) urlField.text = ""
        else urlField.forceActiveFocus()
    }
    function statusColor(s) { return s === "failed" ? Theme.critical : s === "done" ? Theme.fg : s === "running" ? Theme.fg : Theme.fgDim }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 30
                color: Theme.bgAlt
                border.width: 1
                border.color: urlField.activeFocus ? Theme.line : Theme.lineDim
                TextInput {
                    id: urlField
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.fg
                    selectionColor: Theme.fg
                    selectedTextColor: Theme.bg
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSmall
                    clip: true
                    onAccepted: root.submit()
                    Txt { visible: parent.text === ""; text: "https://…  (Enter adds)"; color: Theme.fgFaint; height: parent.height; font.pixelSize: Theme.fontSmall }
                }
            }
            Btn {
                label: "PASTE"
                onClicked: { urlField.text = String(Quickshell.clipboardText || "").trim(); urlField.forceActiveFocus() }
            }
            Btn { label: "ADD"; onClicked: root.submit() }
        }
        Row {
            spacing: 4
            Repeater {
                model: [["auto", "AUTO"], ["video", "VIDEO"], ["audio", "AUDIO mp3"], ["file", "FILE"]]
                Btn {
                    required property var modelData
                    label: modelData[1]
                    active: root.mode === modelData[0]
                    enabled: (modelData[0] !== "video" && modelData[0] !== "audio") || Downloads.has("yt-dlp")
                    fontSize: 10
                    onClicked: root.mode = modelData[0]
                }
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            boundsBehavior: Flickable.StopAtBounds
            model: { Downloads.rev; return Downloads.jobs.slice().reverse() }
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property var j: modelData
                width: ListView.view.width
                implicitHeight: body.implicitHeight + 14
                color: "transparent"
                border.width: 1
                border.color: j.status === "failed" ? Theme.critical : j.status === "running" ? Theme.lineDim : Theme.bgRaised

                ColumnLayout {
                    id: body
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 7
                    spacing: 3
                    RowLayout {
                        Layout.fillWidth: true
                        Txt { Layout.fillWidth: true; text: row.j.title; elide: Text.ElideMiddle; font.pixelSize: Theme.fontSmall; font.bold: true }
                        Txt { text: row.j.tool + " · " + row.j.status; color: root.statusColor(row.j.status); font.pixelSize: 10 }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: row.j.status === "running" || row.j.status === "queued" || row.j.pct > 0
                        AsciiBar {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            clip: true
                            value: row.j.pct
                            nerdIcon: "󰇚"
                            cells: Math.max(6, Math.floor(width / 6.8) - 2)
                            color: Theme.fg
                        }
                        Txt {
                            text: Math.round(row.j.pct * 100) + "%" + (row.j.speed ? "  " + row.j.speed : "") + (row.j.eta ? "  eta " + row.j.eta : "") + (row.j.size ? "  " + row.j.size : "")
                            font.pixelSize: 10
                            color: Theme.fgDim
                        }
                    }
                    Txt {
                        Layout.fillWidth: true
                        visible: row.j.status === "failed" && row.j.lines.length > 0
                        text: row.j.lines.length ? row.j.lines[row.j.lines.length - 1] : ""
                        color: Theme.critical
                        font.pixelSize: 10
                        wrapMode: Text.WrapAnywhere
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                    Row {
                        spacing: 4
                        Btn { visible: (row.j.status === "running" || row.j.status === "queued") && !Downloads.external(row.j); label: "CANCEL"; fontSize: 10; danger: true; onClicked: Downloads.cancel(row.j) }
                        Btn { visible: row.j.status === "failed" || row.j.status === "cancelled"; label: "RETRY"; fontSize: 10; onClicked: Downloads.retry(row.j) }
                        Btn { visible: row.j.status === "done"; label: "OPEN"; fontSize: 10; onClicked: Downloads.openFile(row.j) }
                        Btn { visible: row.j.status === "done"; label: "SHOW ↗"; fontSize: 10; onClicked: Downloads.showInFolder(row.j) }
                        Btn { label: "COPY URL"; fontSize: 10; flat: true; onClicked: Quickshell.clipboardText = row.j.url }
                        Btn { visible: row.j.status !== "running"; label: "×"; fontSize: 10; flat: true; onClicked: Downloads.forget(row.j) }
                    }
                }
            }
            Txt {
                anchors.centerIn: parent
                visible: parent.count === 0
                text: "-- queue empty --"
                color: Theme.fgFaint
                font.pixelSize: Theme.fontSmall
            }
        }

        // unfinished browser downloads
        ColumnLayout {
            Layout.fillWidth: true
            visible: Downloads.browser.length > 0
            spacing: 1
            Txt { text: "IN PROGRESS IN THE BROWSER"; color: Theme.fgDim; font.pixelSize: 10; font.bold: true }
            Repeater {
                model: Downloads.browser
                Txt {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.name.replace(/\.(part|crdownload|download)$/, "") + "   " + SysMon.fmtBytes(modelData.size)
                    font.pixelSize: 10
                    color: Theme.fgFaint
                    elide: Text.ElideMiddle
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Btn { label: "FOLDER ↗"; fontSize: 10; onClicked: Quickshell.execDetached([Config.fileManager, Downloads.dir]) }
            Btn { label: "CLEAR FINISHED"; fontSize: 10; enabled: Downloads.jobs.some(j => j.status !== "running" && j.status !== "queued"); onClicked: Downloads.clearFinished() }
            Item { Layout.fillWidth: true }
            Txt { text: Downloads.queuedCount ? Downloads.queuedCount + " queued" : ""; color: Theme.fgFaint; font.pixelSize: 10 }
        }
    }
}
