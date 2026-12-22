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

    // a part of it: FROM and TO stand under the link, empty for the whole of it
    readonly property bool clipping: mode !== "file" && (startTime.text.trim() !== "" || endTime.text.trim() !== "")
    readonly property var linkTimes: mode === "file" || clipping ? null : Downloads.clipOfLink(urlField.text)      // the moment the link itself points at: offered, not taken unasked
    readonly property var clipInfo: clipping ? Downloads.clipRange(startTime.text, endTime.text) : null
    property bool invalidLink: false
    function resetClip() {
        startTime.text = ""
        endTime.text = ""
        invalidLink = false
    }

    function fillLink() {
        if (!Downloads.pendingUrl || !visible) return
        resetClip()
        urlField.text = Downloads.pendingUrl
        Downloads.pendingUrl = ""
        urlField.forceActiveFocus()
        urlField.selectAll()
    }
    Component.onCompleted: Qt.callLater(root.fillLink)
    Connections {
        target: Downloads
        function onPendingUrlChanged() { root.fillLink() }
    }
    Connections {
        target: root
        function onVisibleChanged() { if (root.visible) Qt.callLater(root.fillLink) }
    }
    function submit() {
        if (clipping && clipInfo.error) return
        const ok = clipping ? Downloads.add(urlField.text, mode, startTime.text, endTime.text)
                            : Downloads.add(urlField.text, mode)
        if (ok) {
            urlField.text = ""
            resetClip()
        } else {
            invalidLink = true
            urlField.forceActiveFocus()
        }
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
                    onTextChanged: root.invalidLink = false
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
            Btn { label: "ADD"; enabled: !root.clipping || !root.clipInfo.error; onClicked: root.submit() }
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
                    onClicked: { root.mode = modelData[0]; if (root.mode === "file") root.resetClip() }
                }
            }
        }
        RowLayout {
            visible: root.mode !== "file"
            Layout.fillWidth: true
            spacing: 6
            Txt { text: "FROM"; font.pixelSize: 10; color: Theme.fgDim }
            TimeField { id: startTime; hint: "start"; onAccepted: root.submit() }
            Txt { text: "TO"; font.pixelSize: 10; color: Theme.fgDim }
            TimeField { id: endTime; hint: "end"; onAccepted: root.submit() }
            Txt {
                visible: !root.linkTimes
                text: !root.clipInfo ? "whole" : root.clipInfo.error ? "" : root.clipInfo.duration
                color: Theme.fgDim
                font.pixelSize: Theme.fontSmall
            }
            Btn {
                visible: !!root.linkTimes
                label: root.linkTimes ? "LINK'S " + [root.linkTimes.from, root.linkTimes.to].filter(t => t !== "").join(" – ") : ""
                fontSize: 10
                onClicked: { const t = root.linkTimes; startTime.text = t.from; endTime.text = t.to; startTime.focusInput() }
            }
        }
        Txt {
            Layout.fillWidth: true
            visible: text !== ""
            text: root.invalidLink ? (root.clipping ? "Enter an HTTP or HTTPS media link" : "Check the link")
                : root.clipInfo ? root.clipInfo.error : ""
            color: Theme.critical
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            boundsBehavior: Flickable.StopAtBounds
            model: Downloads.jobs.slice().reverse()
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property var j: { Downloads.rev; return Object.assign({}, modelData) }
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
                        Txt { visible: !!row.j.clip; text: row.j.clip ? row.j.clip.label : ""; color: Theme.fgDim; font.pixelSize: 10 }
                        Txt { text: row.j.tool + " · " + row.j.status; color: root.statusColor(row.j.status); font.pixelSize: 10 }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: row.j.status === "running" || row.j.status === "queued" || row.j.pct > 0
                        Rectangle {
                            id: track
                            Layout.fillWidth: true
                            Layout.minimumWidth: 50
                            implicitHeight: 8
                            color: Theme.bgRaised
                            clip: true
                            readonly property bool waiting: row.j.status === "running" && row.j.pct < 0
                            Rectangle {
                                height: parent.height
                                width: parent.width * (track.waiting ? 0.25 : Math.max(0, row.j.pct))
                                color: row.j.status === "failed" ? Theme.critical : Theme.accent
                                x: track.waiting ? travel * (parent.width - width) : 0
                                property real travel: 0
                                SequentialAnimation on travel {
                                    running: track.waiting && root.visible
                                    loops: Animation.Infinite
                                    NumberAnimation { to: 1; duration: 850 }
                                    NumberAnimation { to: 0; duration: 850 }
                                }
                            }
                        }
                        Txt {
                            Layout.maximumWidth: body.width * 0.55
                            elide: Text.ElideRight
                            text: (row.j.pct < 0 ? "—" : Math.round(row.j.pct * 100) + "%") + (row.j.speed ? "  " + row.j.speed : "") + (row.j.eta ? "  eta " + row.j.eta : "") + (row.j.size ? "  " + row.j.size : "")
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
                        Btn { visible: (row.j.status === "running" || row.j.status === "queued") && !Downloads.external(row.j); label: "CANCEL"; fontSize: 10; danger: true; onClicked: Downloads.cancel(row.modelData) }
                        Btn { visible: row.j.status === "failed" || row.j.status === "cancelled"; label: "RETRY"; fontSize: 10; onClicked: Downloads.retry(row.modelData) }
                        Btn { visible: row.j.status === "done"; label: "OPEN"; fontSize: 10; onClicked: Downloads.openFile(row.j) }
                        Btn { visible: row.j.status === "done"; label: "SHOW ↗"; fontSize: 10; onClicked: Downloads.showInFolder(row.j) }
                        Btn { label: "COPY URL"; fontSize: 10; flat: true; onClicked: Quickshell.clipboardText = row.j.url }
                        Btn { visible: !Downloads.pending(row.j); label: "×"; fontSize: 10; flat: true; onClicked: Downloads.forget(row.modelData) }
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
            Btn { label: "FOLDER ↗"; fontSize: 10; onClicked: Icons.openFolder(Downloads.dir) }
            Btn { label: "CLEAR FINISHED"; fontSize: 10; enabled: Downloads.jobs.some(j => !Downloads.pending(j)); onClicked: Downloads.clearFinished() }
            Item { Layout.fillWidth: true }
            Txt { text: Downloads.queuedCount ? Downloads.queuedCount + " queued" : ""; color: Theme.fgFaint; font.pixelSize: 10 }
        }
    }
}
