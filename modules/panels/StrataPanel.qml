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
    headerExtra: [
        Btn { visible: Config.noxInStrata; label: "SUMMARISE"; flat: true; fontSize: 10; onClicked: root.summarise() },      // NOX, on this computer
        Btn { label: "FOLDER"; flat: true; fontSize: 10; onClicked: Quickshell.execDetached(["sh", "-c", "mkdir -p \"$1\" && exec sh \"$2\" --fm \"$3\" \"$1\"", "sh", Journal.entryDir, Quickshell.shellPath("scripts/open-folder.sh"), Config.fileManager]) }
    ]

    function dur(s) {
        const h = Math.floor(s / 3600), m = Math.round(s % 3600 / 60)
        return h > 0 ? h + " h " + m + " min" : m + " min"
    }
    onVisibleChanged: if (visible) { Journal.save(); Journal.scan(); Agenda.refreshSoon() }

    RowLayout {
        anchors.fill: parent
        spacing: 10

        StrataDay { Layout.fillWidth: true; Layout.fillHeight: true }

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
                Btn { label: "›"; flat: true; fontSize: 12; enabled: Journal.viewDate < Journal.today; onClicked: Journal.step(1) }
                Btn { label: "TODAY"; flat: true; fontSize: 10; visible: Journal.viewDate !== Journal.today; onClicked: Journal.show(Journal.today) }
            }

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
                    contentHeight: entry.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    TextEdit {
                        id: entry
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

            Column {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: Journal.activeSecs > 0 ? root.dur(Journal.activeSecs) + " at the computer" : "nothing kept at the computer"
                    color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontNormal
                }
                Repeater {
                    model: Journal.appTotals.slice(0, 3)
                    Text {
                        required property var modelData
                        text: modelData.app + "  " + root.dur(modelData.s)
                        color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                    }
                }
                Text {
                    readonly property var tunes: [...new Set((Journal.view.music || []).map(m => m.t))]
                    visible: tunes.length > 0
                    width: parent.width
                    text: "♪ " + tunes.slice(0, 2).join(" · ") + (tunes.length > 2 ? " · +" + (tunes.length - 2) : "")
                    color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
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
