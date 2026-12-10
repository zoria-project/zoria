// StrataMonth.qml — STRATA's month (services/Journal.qml): the weeks of the shown day's month, Monday first; a dot under
// the days something was kept or written, a ring under the days with something still to do (also the days to come: a
// task can be put on any day), the shown day in the accent, today outlined. A click shows that day; the arrows turn the
// month.
import QtQuick
import qs.config
import qs.services

Column {
    id: root
    spacing: 4
    readonly property date shownDay: Journal.dateOf(Journal.viewDate)
    readonly property int year: shownDay.getFullYear()
    readonly property int month: shownDay.getMonth()
    // the cells: blanks before the first, then the days
    readonly property var cells: {
        const first = new Date(year, month, 1)
        const lead = (first.getDay() + 6) % 7
        const days = new Date(year, month + 1, 0).getDate()
        const out = []
        for (let i = 0; i < lead; i++) out.push(0)
        for (let d = 1; d <= days; d++) out.push(d)
        return out
    }
    function keyOf(d) { return Journal.dateKey(new Date(year, month, d)) }

    // the days with a task still open, as keys
    readonly property var owed: {
        const out = {}
        for (const t of Duties.tasks) if (!t.done && t.day !== "") out[t.day] = true
        return out
    }
    function turn(by) { Journal.show(Journal.dateKey(new Date(year, month + by, 1))) }
    Row {
        spacing: 8
        Text {
            width: 7 * 30 - 50
            text: Qt.formatDate(new Date(root.year, root.month, 1), "MMMM yyyy")      // as the bar's calendar names it, not the system locale
            color: Theme.fgDim; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontNormal
        }
        Text { text: "‹"; color: prevM.containsMouse ? Theme.accent : Theme.fgDim; font.pixelSize: Theme.fontNormal + 2
               Accessible.role: Accessible.Button; Accessible.name: "Previous month"
               MouseArea { id: prevM; anchors.fill: parent; anchors.margins: -6; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.turn(-1) } }
        Text { text: "›"; color: nextM.containsMouse ? Theme.accent : Theme.fgDim; font.pixelSize: Theme.fontNormal + 2
               Accessible.role: Accessible.Button; Accessible.name: "Next month"
               MouseArea { id: nextM; anchors.fill: parent; anchors.margins: -6; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.turn(1) } }
    }
    Grid {
        columns: 7
        columnSpacing: 2
        rowSpacing: 2
        Repeater {
            model: ["MO", "TU", "WE", "TH", "FR", "SA", "SU"]
            Text {
                required property var modelData
                width: 28
                horizontalAlignment: Text.AlignHCenter
                text: modelData
                color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
            }
        }
        Repeater {
            model: root.cells
            Rectangle {
                id: cell
                required property var modelData
                readonly property string key: modelData > 0 ? root.keyOf(modelData) : ""
                readonly property bool shown: key === Journal.viewDate
                readonly property bool future: key > Journal.today
                width: 28; height: 26
                radius: Math.min(Theme.radius, 4)
                color: shown ? Theme.accent : cellMouse.containsMouse && modelData > 0 ? Theme.hoverLayer : "transparent"
                border.width: key === Journal.today && !shown ? 1 : 0
                border.color: Theme.accent
                Text {
                    visible: cell.modelData > 0
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 3
                    text: cell.modelData
                    color: cell.shown ? Theme.onAccent : cell.future ? Theme.fgDim : Theme.fg
                    font.family: Theme.font; font.pixelSize: Theme.fontSmall
                }
                Rectangle {
                    visible: cell.modelData > 0 && !!Journal.known[cell.key] && !root.owed[cell.key]
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height - 6
                    width: 4; height: 4; radius: 2
                    color: cell.shown ? Theme.onAccent : Theme.accent
                }
                Rectangle {                    // something still to do that day
                    visible: cell.modelData > 0 && !!root.owed[cell.key]
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: parent.height - 7
                    width: 6; height: 6; radius: 3
                    color: "transparent"
                    border.width: 1; border.color: cell.shown ? Theme.onAccent : Theme.amber
                }
                MouseArea {
                    id: cellMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: cell.modelData > 0
                    cursorShape: Qt.PointingHandCursor
                    onClicked: Journal.show(cell.key)
                }
            }
        }
    }
}
