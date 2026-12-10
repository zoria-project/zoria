// StrataDay.qml — one day of STRATA (services/Journal.qml), the user's pick "A, the logbook": the hours from top to bottom;
// in them the application that was in front (a bar in a colour of its own, its name at the start), the calendar's events
// as outlined blocks, what played as a thin rule, the notes saved as marks. Today has a line at the present moment.
import QtQuick
import qs.config
import qs.services

Flickable {
    id: root
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    contentHeight: 24 * hourH + 12
    topMargin: Journal.lanes.length > 0 ? headH : 0
    readonly property real headH: 34

    property real hourH: 44
    readonly property real labelW: 44
    readonly property real laneW: Math.max(60, width - labelW - 16)
    readonly property real appsX: labelW + 6
    readonly property real appsW: laneW * 0.56
    readonly property real colW: appsW / Math.max(1, Journal.lanes.length)      // one column an application
    readonly property real eventsX: appsX + appsW + 6
    readonly property real eventsW: laneW * 0.26
    readonly property real musicX: eventsX + eventsW + 6
    readonly property real notesX: musicX + 14
    readonly property bool isToday: Journal.viewDate === Journal.today
    function yOf(s) { return 6 + s / 3600 * hourH }
    function short(s) { const h = Math.floor(s / 3600), m = Math.round(s % 3600 / 60); return h > 0 ? h + " h " + m : m + " min" }
    function hm(s) { const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60); return (h < 10 ? "0" : "") + h + ":" + (m < 10 ? "0" : "") + m }
    // each application keeps its colour from day to day: a hash of its name into the theme's few colours
    function appColor(app) {
        let h = 0
        for (let i = 0; i < app.length; i++) h = (h * 31 + app.charCodeAt(i)) >>> 0
        const pal = [Theme.accent, Theme.amber, Theme.fgDim, Qt.tint(Theme.accent, Theme.alpha(Theme.fg, 0.45)), Qt.tint(Theme.amber, Theme.alpha(Theme.bg, 0.45))]
        return pal[h % pal.length]
    }
    // where to look first: an hour before the first thing of the day, or eight o'clock
    function home() {
        const v = Journal.view
        const firsts = (v.apps || []).map(a => a.s).concat((v.music || []).map(m => m.s), Journal.events.map(e => e.allDay ? 8 * 3600 : root.secsOf(e.start)))
        const first = firsts.length ? Math.min(...firsts) : 8 * 3600
        contentY = Math.max(0, Math.min(contentHeight - height, yOf(Math.max(0, first - 3600))))
    }
    function secsOf(d) {
        const day = Journal.dateOf(Journal.viewDate)
        return Math.max(0, Math.min(86400, (d.getTime() - day.getTime()) / 1000))
    }
    Connections { target: Journal; function onViewDateChanged() { Qt.callLater(root.home) } }
    Component.onCompleted: Qt.callLater(home)

    Item {
        width: root.width
        height: root.contentHeight

        Repeater {                                                      // the hours
            model: 25
            Item {
                required property int index
                y: root.yOf(index * 3600)
                width: root.width
                Rectangle { x: root.labelW; width: root.laneW + 10; height: 1; color: Theme.lineDim }
                Text {
                    y: -height / 2
                    width: root.labelW - 6
                    horizontalAlignment: Text.AlignRight
                    text: (parent.index < 10 ? "0" : "") + parent.index + ":00"
                    color: Theme.fgFaint; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall - 1
                }
            }
        }

        Repeater {                                                      // each column's track, faint, the whole day long
            model: Journal.lanes.length
            Rectangle {
                required property int index
                x: root.appsX + index * root.colW
                y: root.yOf(0)
                width: root.colW - 3
                height: 24 * root.hourH
                color: Theme.alpha(Theme.fg, 0.035)
            }
        }
        Repeater {                                                      // the applications in front: one column each
            model: Journal.view.apps || []
            Rectangle {
                id: span
                required property var modelData
                readonly property int lane: Journal.laneOf(modelData.a)
                x: root.appsX + lane * root.colW
                y: root.yOf(modelData.s)
                width: root.colW - 3
                height: Math.max(2, root.yOf(modelData.e) - y)
                radius: Math.min(Theme.radius, 2)
                color: Journal.laneColor(lane)
                MouseArea { id: spanMouse; anchors.fill: parent; hoverEnabled: true }
                Rectangle {
                    visible: spanMouse.containsMouse
                    z: 5
                    x: span.width + 4; y: 0
                    width: tipA.implicitWidth + 10; height: tipA.implicitHeight + 6
                    color: Theme.bgRaised; border.width: 1; border.color: Theme.line; radius: Math.min(Theme.radius, 4)
                    Text {
                        id: tipA
                        anchors.centerIn: parent
                        text: span.modelData.a + "  " + root.hm(span.modelData.s) + "–" + root.hm(span.modelData.e)
                        color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                    }
                }
            }
        }

        Repeater {                                                      // the calendar's events
            model: Journal.events
            Rectangle {
                id: ev
                required property var modelData
                readonly property real s: modelData.allDay ? 0 : root.secsOf(modelData.start)
                readonly property real e: modelData.allDay ? 86400 : root.secsOf(modelData.end)
                x: root.eventsX
                y: root.yOf(s)
                width: root.eventsW
                height: Math.max(16, root.yOf(e) - y)
                color: Theme.alpha(Theme.amber, 0.08)
                border.width: 1; border.color: Theme.amber
                radius: Math.min(Theme.radius, 4)
                Text {
                    x: 5; y: 2; width: ev.width - 10
                    text: ev.modelData.title + (ev.modelData.allDay ? "" : "  " + Qt.formatTime(ev.modelData.start, "HH:mm"))
                    color: Theme.amber; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                    elide: Text.ElideRight
                }
            }
        }

        Repeater {                                                      // what played
            model: Journal.view.music || []
            Rectangle {
                id: tune
                required property var modelData
                x: root.musicX
                y: root.yOf(modelData.s)
                width: 4
                height: Math.max(2, root.yOf(modelData.e) - y)
                radius: 2
                color: Theme.fgFaint
                MouseArea { id: tuneMouse; anchors.fill: parent; anchors.margins: -4; hoverEnabled: true }
                Rectangle {
                    visible: tuneMouse.containsMouse
                    z: 5
                    x: -width - 6; y: 0
                    width: tipM.implicitWidth + 10; height: tipM.implicitHeight + 6
                    color: Theme.bgRaised; border.width: 1; border.color: Theme.line; radius: Math.min(Theme.radius, 4)
                    Text { id: tipM; anchors.centerIn: parent; text: "♪ " + tune.modelData.t; color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1 }
                }
            }
        }

        Repeater {                                                      // the notes saved
            model: Journal.view.notes || []
            Text {
                required property var modelData
                x: root.notesX
                y: root.yOf(modelData.s) - height / 2
                width: Math.max(20, root.width - x - 4)
                text: "✎ " + modelData.n.replace(/\.md$/, "")
                color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1
                elide: Text.ElideRight
            }
        }

        Rectangle {                                                     // now
            visible: root.isToday
            property real nowS: Journal.secs(new Date())
            x: root.labelW - 4
            y: root.yOf(nowS)
            width: root.laneW + 14; height: 1
            color: Theme.accent
            Timer { interval: 60000; running: parent.visible; repeat: true; onTriggered: parent.nowS = Journal.secs(new Date()) }
        }
    }

    Rectangle {                                                         // the columns' names, staying at the top
        visible: Journal.lanes.length > 0
        parent: root                                                    // not the moving content
        x: 0; y: 0; z: 6
        width: root.width; height: root.headH
        color: Theme.bg
        Rectangle { anchors.bottom: parent.bottom; x: root.labelW; width: root.laneW + 10; height: 1; color: Theme.line }
        Repeater {
            model: Journal.lanes
            Item {
                id: head
                required property var modelData
                required property int index
                x: root.appsX + index * root.colW
                width: root.colW - 3
                height: root.headH - 3
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 3; color: Journal.laneColor(head.index) }
                Text {
                    y: 2; width: parent.width
                    text: head.modelData.app
                    color: Theme.fg; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 1; font.bold: true
                    elide: Text.ElideRight
                }
                Text {
                    y: 15; width: parent.width
                    text: root.short(head.modelData.s)
                    color: Theme.fgDim; font.family: Theme.font; font.pixelSize: Theme.fontSmall - 2
                    elide: Text.ElideRight
                }
            }
        }
    }

    Text {
        visible: (Journal.view.apps || []).length === 0 && Journal.events.length === 0 && (Journal.view.music || []).length === 0
        anchors.centerIn: parent
        width: parent.width - 40
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: Config.journal ? (root.isToday ? "The day fills in as you work: what was in front, what played." : Journal.viewDate > Journal.today ? "A day still to come. Put on its checklist what you mean to do then." : "Nothing was kept that day.")
                             : "STRATA keeps nothing now (Settings → STRATA)."
        color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
    }
}
