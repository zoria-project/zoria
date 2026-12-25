// JobsPane.qml — the launcher's "> jobs" (services/Jobs.qml, PRESETS D56): on the left every command of the launcher's own
// and every build and virtual machine that runs outside it, on the right what the selected one says. A build's output is
// there when it writes to a file; a virtual machine has its state instead. Up and Down choose, Enter opens the folder of
// an outside build, Ctrl+C stops a command of the launcher's own (never an outside one).
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services
import qs.components

Rectangle {
    id: root

    signal back()
    readonly property var job: Jobs.current
    readonly property bool own: !!job && !job.outside
    property real now: Date.now()
    Timer { interval: 1000; running: root.visible; repeat: true; triggeredOnStart: true; onTriggered: root.now = Date.now() }

    color: Theme.bg
    border.width: 1
    border.color: Theme.lineDim

    function focusOutput() { terminal.forceActiveFocus() }
    function lasted(j) {
        const s = Math.max(0, Math.round(((j.running ? root.now : j.ended) - j.started) / 1000))
        return s >= 3600 ? Math.floor(s / 3600) + " h " + Math.floor(s % 3600 / 60) + " min" : Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0")
    }
    function gb(bytes) { return bytes >= 1e9 ? (bytes / 1e9).toFixed(1) + " GB" : Math.round(bytes / 1e6) + " MB" }
    function home(path) { return String(path).replace(/^\/home\/[^/]+/, "~") }
    readonly property string tag: !job ? "" : job.kind === "vm" ? Theme.tag("VM") : Theme.tag(Theme.say(job.outside ? "BUILD" : "COMMAND"))
    readonly property string says: {
        Jobs.rev
        const j = job
        if (!j) return "Nothing runs. A command typed after > lands here, and so does every build and virtual machine."
        if (j.kind === "vm") return [["STATE", j.running ? "running" : "off"], ["MEMORY", gb(j.mem)],
            ["CPU", (j.cpu < 0 ? "…" : Math.round(j.cpu * 100 / Math.max(1, j.cores)) + "%") + (j.cores > 0 ? " of " + j.cores + " cores" : "")]]
            .concat(j.disk ? [["DISK", j.disk]] : []).map(r => r[0].padEnd(10) + r[1]).join("\n")
        if (j.outside && !j.hasTail) return j.running ? "Its output goes to its own terminal." : ""
        return j.lines.join("\n")
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            ListView {
                id: list
                Layout.preferredWidth: Math.min(250, root.width * 0.36)
                Layout.fillHeight: true
                Layout.margins: 6
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: Jobs.all.length                 // a count: the rows stay while a job talks, only what they say changes
                currentIndex: Jobs.all.indexOf(Jobs.current)
                highlightFollowsCurrentItem: true
                highlightMoveDuration: 0
                delegate: Rectangle {
                    id: row
                    required property int index
                    readonly property var entry: Jobs.all[index] || null
                    readonly property bool sel: entry !== null && entry === Jobs.current
                    readonly property color soft: sel ? Theme.onAccent : Theme.fgDim
                    width: list.width
                    height: 42
                    radius: Theme.radius > 0 ? Math.min(Theme.radius, 6) : 0
                    color: sel ? Theme.accent : rowMouse.containsMouse ? Theme.bgRaised : "transparent"
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 8
                        Txt { text: row.entry ? "#" + row.entry.id : ""; color: row.soft; font.pixelSize: Theme.fontSmall }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Txt {
                                Layout.fillWidth: true
                                text: row.entry ? row.entry.label || row.entry.cmd : ""
                                textFormat: Text.PlainText
                                color: row.sel ? Theme.onAccent : Theme.fg
                                font.bold: row.sel
                                elide: Text.ElideRight
                            }
                            Txt {
                                Layout.fillWidth: true
                                text: !row.entry ? "" : row.entry.outside ? row.entry.project
                                    : row.entry.running ? "running" : row.entry.code === 0 ? "done" : "exit " + row.entry.code
                                textFormat: Text.PlainText
                                color: !row.sel && row.entry && !row.entry.running && row.entry.code !== 0 ? Theme.critical : row.soft
                                font.pixelSize: Theme.fontSmall
                                elide: Text.ElideRight
                            }
                        }
                        Txt { text: !row.entry ? "" : row.entry.outside && !row.entry.running ? "ended" : root.lasted(row.entry); color: row.soft; font.pixelSize: Theme.fontSmall }
                    }
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: { if (row.entry) Jobs.selectedId = row.entry.id; root.focusOutput() }
                    }
                }
            }

            Rectangle { Layout.fillHeight: true; implicitWidth: 1; color: Theme.lineDim }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 8
                spacing: 6

                Txt {
                    Layout.fillWidth: true
                    visible: !!root.job
                    text: !root.job ? "" : root.tag + "  " + (root.own ? "$ " + root.job.cmd : root.job.cwd ? root.home(root.job.cwd) : root.job.project)
                    textFormat: Text.PlainText
                    color: Theme.fgDim
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                }
                Flickable {
                    id: scroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    property bool follow: true
                    contentWidth: width
                    contentHeight: Math.max(height, terminal.implicitHeight)
                    onMovementEnded: follow = atYEnd

                    TextEdit {
                        id: terminal
                        width: scroll.width
                        height: Math.max(scroll.height, implicitHeight)
                        text: root.says
                        color: Theme.fg
                        selectionColor: Theme.fg
                        selectedTextColor: Theme.bg
                        font.family: Theme.font
                        font.pixelSize: 12
                        wrapMode: Text.WrapAnywhere
                        textFormat: Text.PlainText
                        readOnly: true
                        selectByMouse: true
                        persistentSelection: true
                        activeFocusOnTab: true

                        onTextChanged: if (scroll.follow)
                            Qt.callLater(() => scroll.contentY = Math.max(0, scroll.contentHeight - scroll.height))
                        Keys.onPressed: ev => {
                            const ctrl = ev.modifiers & Qt.ControlModifier
                            if (ctrl && ev.key === Qt.Key_C) {
                                if (selectedText !== "") copy()
                                else if (root.own && root.job.running) Jobs.kill(root.job)
                                ev.accepted = true
                            } else if (ev.key === Qt.Key_Escape) {
                                root.back()
                                ev.accepted = true
                            } else if (ev.key === Qt.Key_Up || ev.key === Qt.Key_Down) {
                                Jobs.step(ev.key === Qt.Key_Up ? -1 : 1)
                                ev.accepted = true
                            } else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) {
                                root.openFolder()
                                ev.accepted = true
                            }
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: !!root.job && !!root.job.outside
                    Txt { text: root.job ? root.lasted(root.job) + (root.job.running ? "" : "   ended") : ""; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
                    Item { Layout.fillWidth: true }
                    Txt { visible: !!root.job && root.job.kind === "build"; text: root.job ? root.gb(root.job.mem || 0) : ""; font.pixelSize: Theme.fontSmall }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 22
            color: Theme.bgRaised
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 4
                Txt {
                    Layout.fillWidth: true
                    font.pixelSize: Theme.fontSmall
                    color: Theme.fgDim
                    text: (Jobs.all.length > 1 ? "↑↓ select   " : "") + (root.own && root.job.running ? "^C stop   " : "")
                        + (root.job && root.job.cwd ? "⏎ open folder   " : "") + "ESC back   drag to select, ^C copies"
                    elide: Text.ElideRight
                }
                Btn {
                    visible: root.own && root.job.running
                    label: "STOP"
                    danger: true
                    fontSize: 9
                    onClicked: Jobs.kill(root.job)
                }
                Btn { label: "BACK"; fontSize: 9; onClicked: root.back() }
            }
        }
    }

    onJobChanged: if (!job || job.id !== shownId) { shownId = job ? job.id : 0; scroll.follow = true }
    property int shownId: 0
    function openFolder() {
        if (!job || !job.cwd) return
        Icons.openFolder(job.cwd)
        Ui.launcher = false
    }
}
