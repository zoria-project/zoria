// StrataDay.qml — one day of STRATA (services/Journal.qml), as the user picked it on 2026-12-21 (the strata mockup):
// on top the day's core, one bar of layers, each application's share of the time; under it the hours from left to
// right, only the ones something happened in, and a row for each application (its colour, its name, its minutes), its
// sittings as bars along the hours; then the calendar's events, the notes saved and what played, each a row of its
// own on the same hours. Today has a line at the present moment. A bar's hover says what, when and how long.
import QtQuick
import QtQuick.Layouts
import qs.config
import qs.services

Item {
    id: root
    readonly property bool isToday: Journal.viewDate === Journal.today
    readonly property real rowH: Theme.px(30)
    readonly property real labelW: Theme.px(132)
    readonly property real laneW: Math.max(60, width - labelW - 4)
    property real nowS: Journal.secs(new Date())
    Timer { interval: 60000; running: root.isToday && root.visible; repeat: true; onTriggered: root.nowS = Journal.secs(new Date()) }

    function secsOf(d) {
        const day = Journal.dateOf(Journal.viewDate)
        return Math.max(0, Math.min(86400, (d.getTime() - day.getTime()) / 1000))
    }
    // the hours shown: from the half hour before the first thing of the day to the one after the last (or now)
    readonly property var span: {
        let lo = 86400, hi = 0
        const take = (s, e) => { lo = Math.min(lo, s); hi = Math.max(hi, e) }
        for (const a of (Journal.view.apps || [])) take(a.s, a.e)
        for (const m of (Journal.view.music || [])) take(m.s, m.e)
        for (const n of (Journal.view.notes || [])) take(n.s, n.s)
        for (const e of Journal.events) if (!e.allDay) take(secsOf(e.start), secsOf(e.end))
        if (isToday && hi > 0) hi = Math.max(hi, nowS)
        if (hi === 0) return [8 * 3600, 20 * 3600]
        let a = Math.floor(lo / 1800) * 1800, b = Math.ceil(hi / 1800) * 1800
        if (b - a < 3600) b = a + 3600
        return [a, Math.min(86400, b)]
    }
    readonly property real t0: span[0]
    readonly property real t1: span[1]
    function xOf(s) { return (Math.max(t0, Math.min(t1, s)) - t0) / (t1 - t0) * laneW }
    readonly property int tickStep: { const h = (t1 - t0) / 3600; return h <= 3 ? 1800 : h <= 8 ? 3600 : h <= 14 ? 7200 : 10800 }
    readonly property var ticks: {
        const out = []
        for (let t = Math.ceil(t0 / tickStep) * tickStep; t <= t1; t += tickStep) out.push(t)
        return out
    }
    function hm(s) { const h = Math.floor(s / 3600) % 24, m = Math.floor(s % 3600 / 60); return (h < 10 ? "0" : "") + h + ":" + (m < 10 ? "0" : "") + m }
    function mins(s) { const h = Math.floor(s / 3600), m = Math.round(s % 3600 / 60); return h > 0 ? h + " h " + m + " min" : Math.max(1, m) + " min" }

    // one hover label for the whole day, kept above the rows (a row's own would be cut at the list's edge)
    property string tipText: ""
    property point tipAt: Qt.point(0, 0)
    function tip(item, text) {
        if (text === "") { tipText = ""; return }
        tipAt = item.mapToItem(root, 0, 0)
        tipText = text
    }

    readonly property bool hasMusic: Config.journalMusic
    readonly property var plays: Journal.view.music || []
    readonly property var notesOf: Journal.view.notes || []
    readonly property bool nothing: (Journal.view.apps || []).length === 0 && Journal.events.length === 0 && plays.length === 0

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ---- the day's core: each application's share, one bar of layers
        Row {
            id: core
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.px(20)
            visible: Journal.activeSecs > 0
            spacing: 2
            Repeater {
                model: Journal.lanes
                Item {
                    id: layer
                    required property var modelData
                    required property int index
                    width: Math.max(2, (core.width - 2 * (Journal.lanes.length - 1)) * modelData.s / Math.max(1, Journal.activeSecs))
                    height: core.height
                    Rectangle { anchors.fill: parent; visible: !Journal.isRest(layer.index); color: Journal.laneColor(layer.index); radius: 2 }
                    StrataHatch { anchors.fill: parent; visible: Journal.isRest(layer.index) }
                    MouseArea {
                        anchors.fill: parent; hoverEnabled: true
                        onContainsMouseChanged: root.tip(layer, containsMouse ? Journal.appName(layer.modelData.app) + "  ·  " + root.mins(layer.modelData.s) + "  ·  " + Math.round(100 * layer.modelData.s / Math.max(1, Journal.activeSecs)) + "%" : "")
                    }
                }
            }
        }
        Row {                                                         // its names, where there is room for them
            Layout.fillWidth: true
            Layout.topMargin: 3
            visible: core.visible
            spacing: 2
            Repeater {
                model: Journal.lanes
                Text {
                    required property var modelData
                    width: Math.max(2, (core.width - 2 * (Journal.lanes.length - 1)) * modelData.s / Math.max(1, Journal.activeSecs))
                    text: width > 64 ? Journal.appName(modelData.app) + " " + Math.round(100 * modelData.s / Math.max(1, Journal.activeSecs)) + "%" : ""
                    color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                    elide: Text.ElideRight
                }
            }
        }

        // ---- the hours
        Item {
            Layout.fillWidth: true
            Layout.topMargin: core.visible ? Theme.px(14) : 0
            Layout.preferredHeight: Theme.px(18)
            Repeater {
                model: root.ticks
                Text {
                    required property var modelData
                    x: root.labelW + Math.min(root.laneW - implicitWidth, Math.max(0, root.xOf(modelData) - implicitWidth / 2))
                    text: root.hm(modelData)
                    color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                }
            }
            Text {
                visible: root.isToday && root.nowS >= root.t0 && root.nowS <= root.t1
                x: root.labelW + root.xOf(root.nowS) - implicitWidth / 2
                y: -2
                text: "now"
                color: Theme.accent; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                Rectangle { anchors.fill: parent; anchors.margins: -2; z: -1; color: Theme.alpha(Theme.surface, 1) }
            }
        }

        // ---- the rows: one an application, then the calendar, the notes, what played
        Flickable {
            id: rows
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentHeight: list.implicitHeight
            onContentYChanged: root.tipText = ""

            Item {
                width: rows.width
                height: Math.max(rows.height, list.implicitHeight)
                Repeater {                                            // the hour lines
                    model: root.ticks
                    Rectangle { required property var modelData; x: root.labelW + root.xOf(modelData); width: 1; height: parent.height; color: Theme.lineDim }
                }
                Rectangle {                                           // now
                    visible: root.isToday && root.nowS >= root.t0 && root.nowS <= root.t1
                    x: root.labelW + root.xOf(root.nowS); z: 3
                    width: 1; height: list.implicitHeight
                    color: Theme.accent
                }

                Column {
                    id: list
                    width: parent.width

                    Repeater {
                        model: Journal.lanes
                        Item {
                            id: laneRow
                            required property var modelData
                            required property int index
                            width: list.width; height: root.rowH
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.lineDim }
                            StrataRowLabel { width: root.labelW; height: root.rowH; name: Journal.appName(laneRow.modelData.app); figure: Math.round(laneRow.modelData.s / 60); swatch: Journal.laneColor(laneRow.index); hatched: Journal.isRest(laneRow.index) }
                            Repeater {
                                model: Journal.blocks.filter(b => b.lane === laneRow.index)
                                Item {
                                    id: sitting
                                    required property var modelData
                                    x: root.labelW + root.xOf(modelData.s)
                                    y: (root.rowH - height) / 2
                                    width: Math.max(2, root.xOf(modelData.e) - root.xOf(modelData.s))
                                    height: Theme.px(14)
                                    Rectangle { anchors.fill: parent; visible: !Journal.isRest(laneRow.index); radius: 2; color: Journal.laneColor(laneRow.index)
                                                border.width: hover.containsMouse ? 1 : 0; border.color: Theme.fg }
                                    StrataHatch { anchors.fill: parent; visible: Journal.isRest(laneRow.index) }
                                    MouseArea {
                                        id: hover
                                        anchors.fill: parent; anchors.margins: -2; hoverEnabled: true
                                        onContainsMouseChanged: root.tip(sitting, containsMouse ? Journal.appName(sitting.modelData.a) + "  ·  " + root.hm(sitting.modelData.s) + "–" + root.hm(sitting.modelData.e) + "  ·  " + root.mins(sitting.modelData.e - sitting.modelData.s) : "")
                                    }
                                }
                            }
                        }
                    }

                    Item {                                            // the calendar's events
                        visible: Journal.events.length > 0
                        width: list.width; height: visible ? root.rowH : 0
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.lineDim }
                        StrataRowLabel { width: root.labelW; height: root.rowH; name: Theme.say("CALENDAR"); figure: Journal.events.length }
                        Repeater {
                            model: Journal.events
                            Rectangle {
                                id: ev
                                required property var modelData
                                readonly property real s: modelData.allDay ? root.t0 : root.secsOf(modelData.start)
                                readonly property real e: modelData.allDay ? root.t1 : root.secsOf(modelData.end)
                                x: root.labelW + root.xOf(s)
                                y: (root.rowH - height) / 2
                                width: Math.max(6, root.xOf(e) - root.xOf(s))
                                height: Theme.px(18)
                                radius: 2
                                color: Theme.alpha(Theme.amber, 0.10)
                                border.width: 1; border.color: Theme.amber
                                clip: true
                                Text {
                                    x: 4; width: parent.width - 8; anchors.verticalCenter: parent.verticalCenter
                                    text: ev.modelData.title
                                    color: Theme.amber; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                                    elide: Text.ElideRight
                                }
                                MouseArea {
                                    anchors.fill: parent; hoverEnabled: true
                                    onContainsMouseChanged: root.tip(ev, containsMouse ? ev.modelData.title + "  ·  " + (ev.modelData.allDay ? "all day" : Qt.formatTime(ev.modelData.start, "HH:mm") + "–" + Qt.formatTime(ev.modelData.end, "HH:mm")) : "")
                                }
                            }
                        }
                    }

                    Item {                                            // the notes saved
                        visible: root.notesOf.length > 0
                        width: list.width; height: visible ? root.rowH : 0
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.lineDim }
                        StrataRowLabel { width: root.labelW; height: root.rowH; name: Theme.say("NOTES"); figure: root.notesOf.length }
                        Repeater {
                            model: root.notesOf
                            Text {
                                id: note
                                required property var modelData
                                x: root.labelW + root.xOf(modelData.s) - width / 2
                                anchors.verticalCenter: parent.verticalCenter
                                text: "✎"
                                color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                                MouseArea {
                                    anchors.fill: parent; anchors.margins: -4; hoverEnabled: true
                                    onContainsMouseChanged: root.tip(note, containsMouse ? note.modelData.n.replace(/\.md$/, "") + "  ·  " + root.hm(note.modelData.s) : "")
                                }
                            }
                        }
                    }

                    Item {                                            // what played
                        visible: root.hasMusic
                        width: list.width; height: visible ? root.rowH : 0
                        StrataRowLabel { width: root.labelW; height: root.rowH; name: Theme.say("PLAYED"); figure: root.plays.length > 0 ? root.plays.length : "" }
                        Text {
                            visible: root.plays.length === 0
                            x: root.labelW + 4; anchors.verticalCenter: parent.verticalCenter
                            text: root.isToday ? "no tracks today" : "no tracks that day"
                            color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                        }
                        Repeater {
                            model: root.plays
                            Rectangle {
                                id: tune
                                required property var modelData
                                x: root.labelW + root.xOf(modelData.s)
                                y: (root.rowH - height) / 2
                                width: Math.max(2, root.xOf(modelData.e) - root.xOf(modelData.s) - 1)
                                height: Theme.px(10)
                                radius: 1
                                color: tuneMouse.containsMouse ? Theme.fg : Theme.fgDim
                                MouseArea {
                                    id: tuneMouse
                                    anchors.fill: parent; anchors.margins: -3; hoverEnabled: true
                                    onContainsMouseChanged: root.tip(tune, containsMouse ? "♪ " + tune.modelData.t + "  ·  " + root.hm(tune.modelData.s) : "")
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Rectangle {                                                       // the hover label
        visible: root.tipText !== ""
        z: 10
        x: Math.max(0, Math.min(root.width - width, root.tipAt.x))
        y: root.tipAt.y > height + 8 ? root.tipAt.y - height - 6 : root.tipAt.y + Theme.px(22)
        width: tipLabel.implicitWidth + 14; height: tipLabel.implicitHeight + 8
        radius: Math.min(Theme.radius, 4)
        color: Theme.fg
        Text {
            id: tipLabel
            anchors.centerIn: parent
            text: root.tipText
            color: Theme.alpha(Theme.surface, 1); font.family: Theme.font; font.pixelSize: Theme.fontSmall
            font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
        }
    }

    Text {
        visible: root.nothing
        anchors.centerIn: parent
        width: parent.width - 40
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: Config.journal ? (root.isToday ? "The day fills in as you work: what was in front, what played." : Journal.viewDate > Journal.today ? "A day still to come. Put on its checklist what you mean to do then." : "Nothing was kept that day.")
                             : "STRATA keeps nothing now (Settings → STRATA)."
        color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
    }
}
