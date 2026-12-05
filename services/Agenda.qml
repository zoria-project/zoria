// Agenda.qml — your events, from the calendars your calendar app keeps on this machine (bin/revish-helper agenda reads .ics files
// and vdir folders; nothing is fetched, nothing is written). Read when the shell starts, when the calendar or CONTROL opens
// and every quarter of an hour; the calendar popup marks the days that have something and lists the chosen day, CONTROL
// shows what is next. Sources: Config.calendarSources (comma-separated files or folders; ~ allowed).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    property var events: []                       // [{ title, start: Date, end: Date, allDay, location, calendar }]
    property int sources: 0
    property string error: ""
    property real readAt: 0
    readonly property string home: Quickshell.env("HOME") || ""
    readonly property var paths: String(Config.calendarSources).split(",").map(s => s.trim()).filter(s => s !== "")
        .map(s => s === "~" ? home : s.startsWith("~/") ? home + s.slice(1) : s)

    property bool again: false                    // asked while a read was running: read once more when it ends
    function refresh() {
        if (reader.running) { again = true; return }
        reader.command = [Quickshell.shellPath("bin/revish-helper"), "agenda"].concat(paths)
        reader.running = true
    }
    function refreshSoon() { if (Date.now() - readAt > 60000) refresh() }       // opening the calendar twice reads once

    function sameDay(a, b) { return a.getFullYear() === b.getFullYear() && a.getMonth() === b.getMonth() && a.getDate() === b.getDate() }
    // the events that touch this day (an all-day event's end is the next midnight, so it is not counted on the day after)
    function on(day) {
        const d0 = new Date(day.getFullYear(), day.getMonth(), day.getDate()), d1 = new Date(d0.getTime() + 86400000)
        return events.filter(e => e.start < d1 && e.end > d0)
    }
    function busy(day) { return on(day).length > 0 }
    // what is still to come, from now: the rest of today first
    function upcoming(n) {
        const now = new Date()
        return events.filter(e => e.end > now).slice(0, n || 3)
    }
    function when(e) {
        const now = new Date(), tomorrow = new Date(now.getFullYear(), now.getMonth(), now.getDate() + 1)
        const day = sameDay(e.start, now) ? "Today" : sameDay(e.start, tomorrow) ? "Tomorrow" : Qt.formatDate(e.start, "ddd d MMM")
        return e.allDay ? day + " · all day" : day + " · " + Qt.formatTime(e.start, "HH:mm") + "–" + Qt.formatTime(e.end, "HH:mm")
    }

    onPathsChanged: refresh()
    readonly property bool looking: Ui.sidebar
    onLookingChanged: if (looking) refreshSoon()                // fresh when CONTROL opens
    Component.onCompleted: refresh()
    Timer { interval: 900000; running: true; repeat: true; onTriggered: root.refresh() }       // a quarter of an hour

    Process {
        id: reader
        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    const o = JSON.parse(text)
                    root.events = (o.events || []).map(e => ({ title: e.title, start: new Date(e.start), end: new Date(e.end),
                        allDay: !!e.allDay, location: e.location || "", calendar: e.calendar || "" }))
                    root.sources = o.sources || 0
                    root.error = o.error || ""
                } catch (err) { root.error = "could not read the calendars" }
                root.readAt = Date.now()
                if (root.again) { root.again = false; Qt.callLater(root.refresh) }
            }
        }
    }
}
