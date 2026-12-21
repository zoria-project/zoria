// StrataPanel.qml — STRATA, the day journal (PRESETS D42; Stacked Timeline of Recorded Activity, Through the Ages), as
// the user picked it on 2026-12-21 (the strata mockup): a ground nothing shows through; on the left the date and the
// day (components/StrataDay.qml: its core and a row an application along the hours) or the week (StrataWeek.qml);
// on the right the month shaded by time at the computer (StrataMonth.qml), the checklist and your own words for the
// day (a markdown file in ~/Documents/Journal, saved as you type). What the record allows (songs kept, forgetting,
// NOX's summary, the folder) is under ⋯. What it keeps is the user's choice: the application in front and what played
// (services/Journal.qml); the calendar's events and the notes saved are read as the day is shown. Everything stays on
// this computer.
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
    solid: true
    property bool menuOpen: false
    // what the day's record allows, out of sight until asked for: one button, a short menu
    headerExtra: [
        Btn { label: "⋯"; flat: true; fontSize: 12; active: root.menuOpen; Accessible.name: "More"; onClicked: root.menuOpen = !root.menuOpen }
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
        spacing: 14

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12

            RowLayout {                                   // the day: its date, its time at the computer, the turning
                Layout.fillWidth: true
                spacing: 4
                Text {
                    text: Qt.formatDate(Journal.dateOf(Journal.viewDate), "dddd, d MMMM")
                    color: Theme.fg; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontLarge
                }
                Text {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    text: Journal.strataMode === "week" ? "" : Journal.activeSecs > 0 ? root.dur(Journal.activeSecs) + " at the computer" : ""
                    color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                    elide: Text.ElideRight
                }
                Btn { label: "‹"; flat: true; fontSize: 12; onClicked: Journal.step(Journal.strataMode === "week" ? -7 : -1) }
                Btn { label: "›"; flat: true; fontSize: 12; onClicked: Journal.step(Journal.strataMode === "week" ? 7 : 1) }
                Btn { label: "TODAY"; flat: true; fontSize: 10; visible: Journal.viewDate !== Journal.today; onClicked: Journal.show(Journal.today) }
                Item { width: 8 }
                Btn { label: "DAY"; flat: true; fontSize: 10; active: Journal.strataMode === "day"; onClicked: Journal.strataMode = "day" }
                Btn { label: "WEEK"; flat: true; fontSize: 10; active: Journal.strataMode === "week"; onClicked: { Journal.strataMode = "week"; Journal.playsMode = "" } }
            }

            StrataDay { Layout.fillWidth: true; Layout.fillHeight: true; visible: Journal.strataMode === "day" && Journal.playsMode === "" }
            StrataWeek { Layout.fillWidth: true; Layout.fillHeight: true; visible: Journal.strataMode === "week"; onDayPicked: day => { Journal.show(day); Journal.strataMode = "day" } }
            // what played, looked through at the pane's whole height (LOOK THROUGH in the menu puts it up)
            StrataPlays { Layout.fillWidth: true; Layout.fillHeight: true; visible: Journal.strataMode === "day" && Journal.playsMode !== ""; onBack: { Journal.playsMode = ""; Journal.playsFilter = "" } }
        }

        Rectangle { Layout.fillHeight: true; width: 1; color: Theme.lineDim }

        ColumnLayout {
            Layout.preferredWidth: 280
            Layout.maximumWidth: 300
            Layout.fillHeight: true
            spacing: 14

            StrataMonth { Layout.fillWidth: true }
            StrataDuties { Layout.fillWidth: true }          // tasks and habits of the day shown

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 6
                Txt { text: Theme.say("ENTRY"); color: Theme.fgDim; font.pixelSize: Theme.fontSmall; font.bold: true }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 90
                    color: Theme.bgAlt
                    border.width: 1; border.color: entry.activeFocus ? Theme.accent : Theme.lineDim
                    radius: Math.min(Theme.radius, 6)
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
            }
        }
    }

    // ---- the menu under ⋯: songs kept or not, the day's record forgotten, NOX's summary, the folder
    MouseArea { anchors.fill: parent; visible: root.menuOpen; z: 19; onClicked: root.menuOpen = false }
    Rectangle {
        visible: root.menuOpen
        z: 20
        anchors.right: parent.right
        y: 0
        width: menuCol.width + 16
        height: menuCol.implicitHeight + 16
        radius: Math.min(Theme.radius, 6)
        color: Theme.bgRaised
        border.width: 1; border.color: Theme.line
        Column {
            id: menuCol
            anchors.centerIn: parent
            width: Theme.px(220)
            spacing: 2
            // Songs are kept only when asked (off by default; the user, 2026-12-10): one switch, here and in Settings → STRATA.
            Btn { width: menuCol.width; label: Config.journalMusic ? "KEEPING SONGS: ON" : "KEEPING SONGS: OFF"; active: Config.journalMusic; flat: true; fontSize: 10; onClicked: root.keepSongs(!Config.journalMusic) }
            Btn { width: menuCol.width; visible: root.musicPlays.length > 0; label: Journal.playsMode === "" ? "LOOK THROUGH WHAT PLAYED" : "BACK TO THE DAY"; flat: true; fontSize: 10
                  onClicked: { Journal.strataMode = "day"; Journal.playsMode = Journal.playsMode === "" ? "order" : ""; Journal.playsFilter = ""; root.menuOpen = false } }
            Btn { width: menuCol.width; visible: Config.noxInStrata; label: "SUMMARISE WITH NOX"; flat: true; fontSize: 10; onClicked: { root.summarise(); root.menuOpen = false } }      // NOX, on this computer
            Btn { width: menuCol.width; label: "OPEN THE FOLDER"; flat: true; fontSize: 10
                  onClicked: { root.menuOpen = false; Quickshell.execDetached(["sh", "-c", "mkdir -p \"$1\" && exec sh \"$2\" --fm \"$3\" \"$1\"", "sh", Journal.entryDir, Quickshell.shellPath("scripts/open-folder.sh"), Config.fileManager]) } }
            Rectangle { width: menuCol.width; height: 1; color: Theme.lineDim }
            Btn { width: menuCol.width; visible: root.musicPlays.length > 0; label: "FORGET THE SONGS"; confirm: true; flat: true; fontSize: 10; onClicked: Journal.forget(Journal.viewDate, "music") }
            // the record of the day shown, gone at two clicks (its file to the Trash; the written entry stays)
            Btn { width: menuCol.width; label: "FORGET THE DAY"; confirm: true; danger: true; flat: true; fontSize: 10; onClicked: Journal.forget(Journal.viewDate, "all") }
        }
    }
}
