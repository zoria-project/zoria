// Agenda.qml — your events, from the calendars your calendar app keeps on this machine (bin/revish-helper agenda reads .ics files
// and vdir folders; optional subscriptions use local snapshots). Read when the shell starts, when the calendar or CONTROL opens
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
        .concat(feeds.map(f => feedDir + "/" + f.id + ".ics"))

    // Keep subscription URLs outside the shared settings/preset export.
    readonly property string feedDir: Quickshell.statePath("calendar-feeds")
    property var feeds: []
    readonly property bool syncing: updater.running
    readonly property bool stale: feeds.some(f => f.failed)
    property string syncError: ""
    property string pendingUrl: ""
    function updateFeeds(action, value) {
        if (syncing) return
        syncError = ""
        pendingUrl = action === "add" ? value.trim() : ""
        updater.stdinEnabled = action === "add"
        updater.command = ["sh", Quickshell.shellPath("scripts/calendar-sync.sh"), feedDir, action,
                           action === "remove" ? value : ""]
        updater.running = true
    }
    function syncNow() { if (feeds.length) updateFeeds("sync", "") }
    FileView {
        id: indexFile
        path: root.feedDir + ".index"
        printErrors: false
        watchChanges: true
        onFileChanged: reload()
        onLoaded: {
            const list = []
            for (const line of text().split("\n")) {
                const f = line.split("\t")
                if (f.length === 4 && /^[a-f0-9]{32}$/.test(f[0]))
                    list.push({ id: f[0], host: f[1], time: new Date(Number(f[2])*1000), failed: f[3] === "1" })
            }
            root.feeds = list
        }
    }
    Process {
        id: updater
        onStarted: {
            if (stdinEnabled) {
                write(root.pendingUrl + "\n")
                root.pendingUrl = ""
                stdinEnabled = false
            }
        }
        onExited: code => {
            root.pendingUrl = ""
            root.syncError = code === 0 ? "" : code === 2 ? "Enter an HTTPS or webcal subscription link."
                : code === 3 ? "Another calendar update is running."
                : code === 4 ? "Up to 12 subscriptions."
                : "Calendar download failed. Check the link or network."
            indexFile.reload()
        }
    }
    Timer {
        running: Panels.hostKey === "" && Settings.loaded && root.feeds.length > 0 && Config.calendarSync !== "manual"
        interval: Config.calendarSync === "15 min" ? 900000 : Config.calendarSync === "hourly" ? 3600000 : 21600000
        repeat: true
        onTriggered: root.syncNow()
    }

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
        const d0 = new Date(day.getFullYear(), day.getMonth(), day.getDate()), d1 = new Date(day.getFullYear(), day.getMonth(), day.getDate()+1)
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
