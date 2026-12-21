// StrataWeek.qml — STRATA's week (the strata mockup, 2026-12-21): the same rows as the day, an application each (the
// five with the most time that week, the rest shared), across the seven days of the shown day's week, Monday first.
// A cell is a column as tall as that day's minutes, with them written; a day's head has its total, and a click on it
// shows that day.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services

Item {
    id: root
    signal dayPicked(string day)
    readonly property real rowH: Theme.px(30)
    readonly property real labelW: Theme.px(132)
    readonly property real colW: Math.max(40, (width - labelW) / 7)
    readonly property var stats: Journal.weekKeys.map(k => Journal.statsOf(k))
    // the week's applications, most first; past five they share a row
    readonly property var rowsOf: {
        const t = {}
        for (const d of stats) for (const a in d.apps) t[a] = (t[a] || 0) + d.apps[a]
        const all = Object.keys(t).map(a => ({ app: a, s: t[a] })).sort((x, y) => y.s - x.s)
        const top = all.slice(0, 5).map(a => ({ app: a.app, s: a.s, rest: false, apps: [a.app] }))
        const rest = all.slice(5)
        if (rest.length) top.push({ app: rest.length === 1 ? rest[0].app : "other (" + rest.length + ")", s: rest.reduce((n, a) => n + a.s, 0), rest: rest.length > 1, apps: rest.map(a => a.app) })
        return top
    }
    function cell(dayIndex, row) { let n = 0; for (const a of row.apps) n += stats[dayIndex].apps[a] || 0; return n }
    readonly property real most: {
        let m = 1
        for (let d = 0; d < 7; d++) for (const r of rowsOf) m = Math.max(m, cell(d, r))
        return m
    }
    readonly property real weekTotal: stats.reduce((n, d) => n + d.total, 0)
    function colour(i) {
        const dark = ["#c8964a", "#7d93a3", "#c0694a", "#8a9a62", "#ddcfa8"]
        const light = ["#946420", "#4a6273", "#9a4529", "#5b6a36", "#7d6c43"]
        return i < 5 && !rowsOf[i].rest ? (Theme.lightInk ? dark : light)[i] : Theme.fgDim
    }
    function short(s) { const h = Math.floor(s / 3600), m = Math.round(s % 3600 / 60); return s <= 0 ? "" : h > 0 ? h + " h " + (m < 10 ? "0" : "") + m : m + "" }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Item {                                                        // the days, with their totals
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.px(40)
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.weekTotal > 0 ? Journal.dateOf(Journal.weekKeys[0]).toLocaleDateString(Qt.locale("en_GB"), "d MMM") + " – " + Journal.dateOf(Journal.weekKeys[6]).toLocaleDateString(Qt.locale("en_GB"), "d MMM") : ""
                color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
            }
            Repeater {
                model: Journal.weekKeys
                Rectangle {
                    id: head
                    required property string modelData
                    required property int index
                    readonly property bool shown: modelData === Journal.viewDate
                    x: root.labelW + index * root.colW
                    width: root.colW - 4; height: parent.height - 4
                    radius: Math.min(Theme.radius, 4)
                    color: headMouse.containsMouse ? Theme.hoverLayer : "transparent"
                    border.width: shown ? 1 : 0; border.color: Theme.accent
                    Column {
                        anchors.centerIn: parent
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: Journal.dateOf(head.modelData).toLocaleDateString(Qt.locale("en_GB"), "ddd d")
                            color: head.modelData === Journal.today ? Theme.accent : head.modelData > Journal.today ? Theme.fgFaint : Theme.fg
                            font.family: Theme.font; font.pixelSize: Theme.fontSmall
                            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: root.short(root.stats[head.index].total) || "·"
                            color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        }
                    }
                    MouseArea { id: headMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.dayPicked(head.modelData) }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
        }

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentHeight: weekRows.implicitHeight
            Column {
                id: weekRows
                width: parent.width
                Repeater {
                    model: root.rowsOf
                    Item {
                        id: row
                        required property var modelData
                        required property int index
                        width: weekRows.width; height: root.rowH
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.lineDim }
                        Rectangle { x: 2; anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 2; color: root.colour(row.index) }
                        Text {
                            x: 16; width: root.labelW - 64; anchors.verticalCenter: parent.verticalCenter
                            text: Journal.appName(row.modelData.app)
                            color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                            elide: Text.ElideRight
                        }
                        Text {
                            x: root.labelW - 12 - width; anchors.verticalCenter: parent.verticalCenter
                            text: root.short(row.modelData.s)
                            color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                        }
                        Repeater {
                            model: 7
                            Item {
                                id: dayCell
                                required property int index
                                readonly property real secs: root.cell(index, row.modelData)
                                x: root.labelW + index * root.colW + 4
                                width: root.colW - 12; height: root.rowH
                                Rectangle {                    // a column as tall as the minutes: it fits however narrow the day is
                                    visible: dayCell.secs > 0
                                    anchors.bottom: parent.bottom; anchors.bottomMargin: Theme.px(5)
                                    width: Theme.px(8)
                                    height: Math.max(2, (root.rowH - Theme.px(10)) * dayCell.secs / root.most)
                                    radius: 1
                                    color: root.colour(row.index)
                                    opacity: row.modelData.rest ? 0.6 : 1
                                }
                                Text {
                                    visible: dayCell.secs >= 60
                                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                                    text: root.short(dayCell.secs)
                                    color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 2
                                    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Text {
        visible: root.weekTotal === 0
        anchors.centerIn: parent
        text: "Nothing was kept this week."
        color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
    }
}
