// StrataMonth.qml — STRATA's month (services/Journal.qml): the weeks of the shown day's month, Monday first; a day is
// shaded by its time at the computer (four steps, the legend under it), a dot under a day only written about, a ring
// under the days with something still to do (also the days to come: a task can be put on any day), the shown day in
// the accent, today outlined. A click shows that day; the arrows turn the month.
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
    readonly property real cellW: Math.max(24, Math.floor((width - 12) / 7))
    // the shading: under an hour, under three, under six, more
    function level(secs) { return secs <= 0 ? 0 : secs < 3600 ? 1 : secs < 3 * 3600 ? 2 : secs < 6 * 3600 ? 3 : 4 }
    function shade(n) { return n === 0 ? "transparent" : Theme.alpha(Theme.amber, [0, 0.13, 0.26, 0.42, 0.6][n]) }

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
            width: 7 * root.cellW - 40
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
                width: root.cellW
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
                readonly property int lvl: key !== "" && !future && !!Journal.known[key] ? root.level(Journal.statsOf(key).total) : 0
                width: root.cellW; height: 26
                radius: Math.min(Theme.radius, 4)
                color: shown ? Theme.accent : cellMouse.containsMouse && modelData > 0 ? Theme.hoverLayer : root.shade(lvl)
                border.width: key === Journal.today && !shown ? 1 : 0
                border.color: Theme.accent
                Text {
                    visible: cell.modelData > 0
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 3
                    text: cell.modelData
                    // the two deepest shades of a light colour under light ink: dark figures, to stay readable
                    color: cell.shown ? Theme.onAccent : cell.future ? Theme.fgDim : cell.lvl >= 3 && Theme.lightInk && Theme.amber.hslLightness > 0.55 ? Theme.bg : Theme.fg
                    font.family: Theme.font; font.pixelSize: Theme.fontSmall
                    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                }
                Rectangle {
                    visible: cell.modelData > 0 && !!Journal.known[cell.key] && cell.lvl === 0 && !root.owed[cell.key]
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
    Row {                                                             // the shading's legend
        spacing: 4
        topPadding: 2
        Text { text: "less"; color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 2; anchors.verticalCenter: parent.verticalCenter }
        Repeater {
            model: [0, 1, 2, 3, 4]
            Rectangle {
                required property int modelData
                width: 10; height: 10; radius: 2
                anchors.verticalCenter: parent.verticalCenter
                color: modelData === 0 ? Theme.hoverLayer : root.shade(modelData)
            }
        }
        Text { text: "more time at the computer"; color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 2; anchors.verticalCenter: parent.verticalCenter }
    }
}
