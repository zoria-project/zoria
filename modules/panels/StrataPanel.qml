// StrataPanel.qml — STRATA, the day journal (PRESETS D42; Stacked Timeline of Recorded Activity, Through the Ages): the
// user's pick "A, the logbook". On the left the day's hours (components/StrataDay.qml); on the right the date, your own
// words for it (a markdown file in ~/Documents/Journal, saved as you type), the month (StrataMonth.qml) and the day in
// numbers. What it keeps is the user's choice: the application in front and what played (services/Journal.qml); the
// calendar's events and the notes saved are read as the day is shown. Everything stays on this computer.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

FloatingPanel {
    id: root
    key: "strata"
    defaultWidth: 900
    defaultHeight: 680
    minWidth: 600
    minHeight: 420

    subtitle: Config.journal ? "kept on this computer only" : "keeping nothing now (Settings → STRATA)"
    // its window is a process of its own (services/Panels.qml, hosted): NOX is the shell's, so the shell is asked
    function summarise() {
        if (Panels.hostKey !== "") Quickshell.execDetached(["qs", "-p", Quickshell.shellDir, "ipc", "call", "nox", "strata", Journal.viewDate])
        else Nox.summariseDay(Journal.viewDate)
    }
    // Songs are kept only when asked (off by default; the user, 2026-12-10): one switch, here and in Settings → STRATA.
    // The window is a process of its own, so the shell is told (it does the keeping) and this one follows at once.
    function keepSongs(on) {
        if (Panels.hostKey !== "") {
            Quickshell.execDetached(["qs", "-p", Quickshell.shellDir, "ipc", "call", "action", "setting", "config.journalMusic", on ? "true" : "false"])
            Config.journalMusic = on
        } else Settings.set(Settings.schema.find(i => i.key === "journalMusic"), on)
    }
    headerExtra: [
        Btn { label: Config.journalMusic ? "SONGS: ON" : "SONGS: OFF"; active: Config.journalMusic; flat: true; fontSize: 10; onClicked: root.keepSongs(!Config.journalMusic) },
        // the record of the day shown, gone at two clicks (its file to the Trash; the written entry stays)
        Btn { label: "FORGET DAY"; confirm: true; danger: true; flat: true; fontSize: 10; onClicked: Journal.forget(Journal.viewDate, "all") },
        Btn { visible: Config.noxInStrata; label: "SUMMARISE"; flat: true; fontSize: 10; onClicked: root.summarise() },      // NOX, on this computer
        Btn { label: "FOLDER"; flat: true; fontSize: 10; onClicked: Quickshell.execDetached(["sh", "-c", "mkdir -p \"$1\" && exec sh \"$2\" --fm \"$3\" \"$1\"", "sh", Journal.entryDir, Quickshell.shellPath("scripts/open-folder.sh"), Config.fileManager]) }
    ]

    function dur(s) {
        const h = Math.floor(s / 3600), m = Math.round(s % 3600 / 60)
        return h > 0 ? h + " h " + m + " min" : m + " min"
    }
    function hm(s) {
        const h = Math.floor(s / 3600), m = Math.floor((s % 3600) / 60)
        return (h < 10 ? "0" : "") + h + ":" + (m < 10 ? "0" : "") + m
    }
    readonly property var musicPlays: Config.journalMusic ? (Journal.view.music || []) : []
    onVisibleChanged: if (visible) { Journal.save(); Journal.scan(); Agenda.refreshSoon() }

    RowLayout {
        anchors.fill: parent
        spacing: 10

        StrataDay { Layout.fillWidth: true; Layout.fillHeight: true; visible: Journal.playsMode === "" }
        // what played, looked through at the pane's whole height (LOOK THROUGH under WHAT PLAYED puts it up)
        StrataPlays { Layout.fillWidth: true; Layout.fillHeight: true; visible: Journal.playsMode !== ""; onBack: { Journal.playsMode = ""; Journal.playsFilter = "" } }

        Rectangle { Layout.fillHeight: true; width: 1; color: Theme.lineDim }

        ColumnLayout {
            Layout.preferredWidth: 300
            Layout.maximumWidth: 320
            Layout.fillHeight: true
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Text {
                    Layout.fillWidth: true
                    text: Qt.formatDate(Journal.dateOf(Journal.viewDate), "dddd, d MMMM")
                    color: Theme.fg; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontLarge
                    elide: Text.ElideRight
                }
                Btn { label: "‹"; flat: true; fontSize: 12; onClicked: Journal.step(-1) }
                Btn { label: "›"; flat: true; fontSize: 12; onClicked: Journal.step(1) }
                Btn { label: "TODAY"; flat: true; fontSize: 10; visible: Journal.viewDate !== Journal.today; onClicked: Journal.show(Journal.today) }
            }

            StrataDuties { Layout.fillWidth: true }          // tasks and habits of the day shown

            Txt { text: Theme.say("YOUR ENTRY"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 120
                color: Theme.bgAlt
                border.width: 1; border.color: entry.activeFocus ? Theme.accent : Theme.line
                radius: Math.min(Theme.radius, 8)
                Flickable {
                    anchors.fill: parent; anchors.margins: 8
                    // Mouse drag belongs to TextEdit. Keep wheel and touch scrolling.
                    Component.onCompleted: if ("acceptedButtons" in this) acceptedButtons = Qt.NoButton
                    contentHeight: entry.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    TextEdit {
                        id: entry
                        selectByMouse: true
                        persistentSelection: true
                        textFormat: TextEdit.PlainText
                        property bool filling: false
                        width: parent.width
                        wrapMode: TextEdit.Wrap
                        color: Theme.fg
                        selectionColor: Theme.accent
                        selectedTextColor: Theme.onAccent
                        font.family: Theme.font
                        font.pixelSize: Theme.fontNormal
                        onTextChanged: if (!filling && Journal.entryLoaded) Journal.setEntry(text)
                        Component.onCompleted: if (Journal.entryLoaded) { filling = true; text = Journal.entry; filling = false }
                        Text {
                            visible: entry.text === ""
                            text: "What was this day?"
                            color: Theme.fgFaint; font: entry.font
                        }
                    }
                }
                // a day's words arrive from its file; filling them in is not an edit
                Connections {
                    target: Journal
                    function onEntryLoadedChanged() {
                        if (!Journal.entryLoaded) return
                        entry.filling = true
                        entry.text = Journal.entry
                        entry.filling = false
                    }
                }
            }

            StrataMonth { Layout.fillWidth: true }

            // ------------------------------------------------ What played (ROADMAP 47: full chronological play list)
            RowLayout {
                Layout.fillWidth: true
                visible: Config.journalMusic
                Txt {
                    Layout.fillWidth: true
                    text: Theme.say("WHAT PLAYED") + (root.musicPlays.length > 0 ? "  ·  " + root.musicPlays.length + "  ·  " + root.dur(Journal.playsTotal(root.musicPlays)) : "")
                    color: Theme.fgDim
                    font.pixelSize: Theme.fontSmall
                    font.bold: true
                }
                Btn {
                    visible: root.musicPlays.length > 0
                    label: Journal.playsMode === "" ? "LOOK THROUGH" : "THE DAY"
                    flat: true; fontSize: 10
                    onClicked: { Journal.playsMode = Journal.playsMode === "" ? "order" : ""; Journal.playsFilter = "" }
                }
                Btn { visible: root.musicPlays.length > 0; label: "CLEAR"; confirm: true; flat: true; fontSize: 10; onClicked: Journal.forget(Journal.viewDate, "music") }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: root.musicPlays.length > 0 ? Math.min(Theme.px(164), Math.max(Theme.px(72), root.musicPlays.length * Theme.px(36) + 12)) : Theme.px(32)
                visible: Config.journalMusic
                color: Theme.bgAlt
                border.width: 1
                border.color: Theme.lineDim
                radius: Math.min(Theme.radius, 8)

                ListView {
                    id: playHistoryList
                    anchors.fill: parent
                    anchors.margins: 6
                    clip: true
                    spacing: 4
                    visible: root.musicPlays.length > 0
                    model: root.musicPlays
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: Rectangle {
                        id: playRow
                        required property var modelData
                        required property int index
                        readonly property var parts: String(modelData.t || "").split(" — ")
                        readonly property string artistText: modelData.artist || (parts.length > 1 ? parts[0] : "")
                        readonly property string trackText: modelData.track || (parts.length > 1 ? parts.slice(1).join(" — ") : String(modelData.t || ""))
                        readonly property string spanTime: modelData.e > modelData.s + 45
                            ? root.hm(modelData.s) + "–" + root.hm(modelData.e)
                            : root.hm(modelData.s)
                        width: ListView.view.width
                        height: Theme.px(32)
                        radius: Math.min(Theme.radius, 5)
                        color: index % 2 === 1 ? Qt.alpha(Theme.fg, 0.03) : "transparent"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            anchors.rightMargin: 6
                            spacing: 6

                            Text {
                                text: "♪"
                                color: Theme.accent
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSmall
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    Layout.fillWidth: true
                                    text: playRow.trackText
                                    color: Theme.fg
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSmall
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    visible: playRow.artistText !== ""
                                    text: playRow.artistText
                                    color: Theme.fgDim
                                    font.family: Theme.font
                                    font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                                    elide: Text.ElideRight
                                }
                            }
                            Text {
                                text: playRow.spanTime
                                color: Theme.fgFaint
                                font.family: Theme.terminalFont
                                font.pixelSize: Math.max(9, Theme.fontSmall - 1)
                            }
                            Text {                                      // this one play, forgotten at a click
                                text: Theme.gClose
                                color: forgetOne.containsMouse ? Theme.critical : Theme.fgFaint
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSmall
                                Accessible.name: "Forget this play"
                                MouseArea {
                                    id: forgetOne
                                    anchors.fill: parent; anchors.margins: -5
                                    hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    onClicked: Journal.forget(Journal.viewDate, "play:" + playRow.index)
                                }
                            }
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: root.musicPlays.length === 0
                    text: "No tracks recorded on this day."
                    color: Theme.fgFaint
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSmall - 1
                }
            }

            Column {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: Journal.activeSecs > 0 ? root.dur(Journal.activeSecs) + " at the computer" : "nothing kept at the computer"
                    color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal
                }
                Repeater {
                    model: Journal.lanes                // every column of the day, as a bar of its time
                    Item {
                        id: total
                        required property var modelData
                        required property int index
                        width: parent.width
                        height: Theme.px(18)
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.max(3, (parent.width - 150) * total.modelData.s / Math.max(1, Journal.lanes[0].s))
                            height: 8
                            radius: 2
                            color: Journal.laneColor(total.index)
                        }
                        Text {
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            width: 142
                            horizontalAlignment: Text.AlignRight
                            text: Journal.appName(total.modelData.app) + "  " + root.dur(total.modelData.s)
                            color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                            elide: Text.ElideLeft
                        }
                    }
                }
                Text {
                    readonly property int nEvents: Journal.events.length
                    readonly property int nNotes: (Journal.view.notes || []).length
                    visible: nEvents + nNotes > 0
                    text: [nEvents ? nEvents + (nEvents === 1 ? " event" : " events") : "", nNotes ? nNotes + (nNotes === 1 ? " note" : " notes") : ""].filter(s => s).join(" · ")
                    color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                }
            }
        }
    }
}
