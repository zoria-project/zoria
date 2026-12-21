// Journal.qml — STRATA, the day journal (PRESETS D42; Stacked Timeline of Recorded Activity, Through the Ages). It keeps,
// on this computer only, what the user chose to have kept: which application was in front and for how long (its name,
// never a window's title) and what was playing; the calendar's events and the notes saved come from Agenda and Notes as
// the day is shown. Your own words for a day are a plain markdown file, ~/Documents/Journal/YYYY-MM-DD.md, editable with
// anything. Nothing leaves the machine.
//
// The record of a day: $XDG_STATE_HOME/zoria/strata/YYYY-MM-DD.json,
//   date; apps: a list of (a: the application, s: from, e: to); music: (t: "artist — title", s, e);
//   notes: (n: the name, s: saved). Times in seconds since that day's midnight. (No curly brace above the pragma:
//   Quickshell stops looking for it at the first one, and the file would not be a singleton.)
// Idle time (five minutes without input, a playing video excepted) is not counted. ZORIA_JOURNAL_DIR moves the entries
// (the tests' private folder); a test session's state folder is its own already.
pragma Singleton
import QtQuick
import QtQml
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import qs.config

Singleton {
    id: root

    readonly property string home: Quickshell.env("HOME") || ""
    readonly property string stateDir: (Quickshell.env("XDG_STATE_HOME") || home + "/.local/state") + "/zoria/strata"
    readonly property string entryDir: Quickshell.env("ZORIA_JOURNAL_DIR") || (home + "/" + Config.journalDir)
    function dateKey(d) { return Qt.formatDate(d, "yyyy-MM-dd") }
    function dateOf(key) { const p = String(key).split("-").map(Number); return new Date(p[0], p[1] - 1, p[2]) }
    function secs(d) { return d.getHours() * 3600 + d.getMinutes() * 60 + d.getSeconds() }
    function q(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'" }

    // ------------------------------------------------------------------ today, as it is kept
    property string today: dateKey(new Date())
    property var record: ({ date: today, apps: [], music: [], notes: [] })
    property bool recordLoaded: false
    property bool dirty: false
    property int lastMusicGen: -1
    readonly property int sampleMs: 30000
    readonly property int gap: sampleMs / 1000 * 2 + 5             // a span goes on across this much silence, not more

    IdleMonitor { id: idleMon; enabled: Config.journal; timeout: 300; respectInhibitors: true }

    // the application in front, by name only
    function activeApp() {
        const id = Windows.activeId
        if (!id) return ""
        const app = String(typeof id === "object" ? (id.appId || "") : (Windows.classes[id] || "")).toLowerCase()
        return own(app) ? "" : app
    }
    // the shell's own windows (its panels, settings, SCRIBE: all one Quickshell process) are not an application you used
    function own(app) { return app === "quickshell" || app === "org.quickshell" || app.startsWith("org.quickshell.") }
    // the last span goes on while the same thing lasts; a change closes it now and opens the next
    function touch(list, key, value, s) {
        const l = list.slice()
        const last = l.length ? l[l.length - 1] : null
        if (last && last.e >= s - gap) {
            if (last[key] === value) { l[l.length - 1] = Object.assign({}, last, { e: s }); return l }
            l[l.length - 1] = Object.assign({}, last, { e: s })
        }
        const span = { s: s, e: s }
        span[key] = value
        l.push(span)
        return l
    }
    // Music plays: extend the current play while the same song continues uninterrupted, or open a distinct chronological
    // entry on a new song OR a replay of the same song (`gen` increments on track change, rewind-to-start, or Repeat-One).
    function touchMusic(list, labelText, artistName, trackName, s, gen, solo) {
        const l = list.slice()
        const sameGen = gen === lastMusicGen || lastMusicGen < 0
        // the play that goes on: the latest entry of this song (two players at once take turns being the last one)
        for (let i = l.length - 1; i >= Math.max(0, l.length - 4); i--) {
            const m = l[i]
            if (m.t !== labelText || m.e < s - gap) continue
            if (!sameGen && i === l.length - 1) break                  // the same song started again: a play of its own
            lastMusicGen = gen
            l[i] = Object.assign({}, m, { e: Math.max(m.s, s), artist: artistName || m.artist || "", track: trackName || m.track || "" })
            return l
        }
        const last = l.length ? l[l.length - 1] : null
        if (solo && last && last.e >= s - gap) l[l.length - 1] = Object.assign({}, last, { e: Math.max(last.s, s) })
        lastMusicGen = gen
        l.push({ t: labelText, artist: artistName || "", track: trackName || "", s: s, e: s })
        return l
    }
    function sample() {
        if (!Config.journal || !recordLoaded || !recorder) return
        const now = new Date()
        const k = dateKey(now)
        if (k !== today) { save(); rollTo(k); return }                 // a new day: the old one is kept, today starts empty
        const s = secs(now)
        const r = Object.assign({}, record)
        let changed = false
        const app = activeApp()
        if (Config.journalApps && !idleMon.isIdle && app !== "") { r.apps = touch(r.apps || [], "a", app, s); changed = true }
        if (Config.journalMusic) {
            // every music player that plays (not only the one the panel shows; never a browser or a video player)
            const shown = Media.active ? String(Media.active.dbusName || "") : ""
            for (const m of Media.musicNow) {
                r.music = touchMusic(r.music || [], m.label, m.artist, m.track, s, m.who === shown ? Media.playGeneration : lastMusicGen, Media.musicNow.length === 1)
                changed = true
            }
        }
        if (changed) { record = r; dirty = true }
    }
    // notes saved today (SCRIBE): the latest time of each
    function noteNotes() {
        if (!Config.journal || !recordLoaded || !recorder) return
        const d0 = dateOf(today).getTime(), d1 = d0 + 86400000
        const notes = (record.notes || []).slice()
        let changed = false
        for (const f of Notes.files) {
            if (f.mtime < d0 || f.mtime >= d1) continue
            const s = Math.floor((f.mtime - d0) / 1000)
            const i = notes.findIndex(n => n.n === f.name)
            if (i < 0) { notes.push({ n: f.name, s: s }); changed = true }
            else if (notes[i].s !== s) { notes[i] = { n: f.name, s: s }; changed = true }
        }
        if (changed) { record = Object.assign({}, record, { notes: notes }); dirty = true }
    }
    function save() {
        if (!dirty || !recorder) return
        dirty = false
        todayFile.setText(JSON.stringify(record) + "\n")
        if (viewDate === today) known = Object.assign({}, known, { [today]: true })
    }
    function rollTo(k) {
        recordLoaded = false
        today = k
        record = { date: k, apps: [], music: [], notes: [] }
    }

    // ------------------------------------------------------------------ forgetting (the user: "easy to delete")
    // what: "play:N" (one line of what played), "music", "apps", or "all" (the whole record of that day: the file goes
    // to the Trash; your own words for the day, the markdown entry, are never touched). Only the recorder changes a
    // record; STRATA's own window asks the shell (ipc: strata forget DAY WHAT).
    function pruned(d, what) {
        const r = { date: d.date, apps: (d.apps || []).slice(), music: (d.music || []).slice(), notes: (d.notes || []).slice() }
        if (what === "music") r.music = []
        else if (what === "apps") r.apps = []
        else if (what === "all") { r.apps = []; r.music = []; r.notes = [] }
        else if (what.startsWith("play:")) { const i = parseInt(what.slice(5)); if (i >= 0 && i < r.music.length) r.music.splice(i, 1) }
        return r
    }
    function forget(day, what) {
        if (!/^\d{4}-\d{2}-\d{2}$/.test(String(day)) || !/^(music|apps|all|play:\d+)$/.test(String(what))) return
        if (!recorder) { Quickshell.execDetached(["qs", "-p", Quickshell.shellDir, "ipc", "call", "strata", "forget", day, what]); return }
        if (day === today) {
            record = pruned(record, what)
            if (what === "music" || what === "all") lastMusicGen = -1
            dirty = true
            save()
            return
        }
        if (what === "all") {
            trasher.day = day
            trasher.command = ["sh", "-c", "f=\"$1\"; [ -f \"$f\" ] || exit 0; gio trash -- \"$f\" 2>/dev/null || rm -f -- \"$f\"", "sh", stateDir + "/" + day + ".json"]
            trasher.running = true
            return
        }
        editor.what = what
        editor.path = ""
        editor.path = stateDir + "/" + day + ".json"
    }
    Process {
        id: trasher
        property string day: ""
        onExited: { if (root.viewDate === day) root.viewRecord = { date: day, apps: [], music: [], notes: [] }; root.scan() }
    }
    FileView {
        id: editor
        property string what: ""
        printErrors: false
        onLoaded: {
            if (what === "") return
            const w = what
            what = ""
            try {
                const r = root.pruned(JSON.parse(text()), w)
                setText(JSON.stringify(r) + "\n")
                if (root.viewDate === r.date) root.viewRecord = r
            } catch (e) {}
        }
    }

    // Only the shell keeps the record. STRATA's window is a process of its own (services/Panels.qml, hosted): there this
    // service reads the day the shell writes, follows the file, and never samples or saves.
    readonly property bool recorder: (Quickshell.env("ZORIA_APP") || "") === ""
    Timer { interval: root.sampleMs; running: Config.journal && root.recorder; repeat: true; triggeredOnStart: true; onTriggered: root.sample() }
    Timer { interval: 60000; running: Config.journal && root.recorder; repeat: true; onTriggered: root.save() }
    Connections { target: Windows; function onActiveIdChanged() { root.sample() } }
    Connections { target: Media; function onLabelChanged() { root.sample() } function onPlayingChanged() { root.sample() } function onPlayGenerationChanged() { root.sample() } function onMusicNowChanged() { root.sample() } }
    Connections { target: Notes; function onFilesChanged() { root.noteNotes() } }
    Component.onDestruction: save()

    FileView {
        id: todayFile
        path: root.stateDir + "/" + root.today + ".json"
        printErrors: false
        watchChanges: !root.recorder
        onFileChanged: reload()
        onLoaded: {
            try {
                const d = JSON.parse(text())
                if (d && d.date === root.today) root.record = { date: d.date, apps: d.apps || [], music: d.music || [], notes: d.notes || [] }
            } catch (e) {}
            root.recordLoaded = true
        }
        onLoadFailed: root.recordLoaded = true
    }

    // ------------------------------------------------------------------ the day shown in the panel
    property string viewDate: today
    // ---- looking through what played (ROADMAP 89): "" is the day itself; "order" every play with the hours between,
    // "song" each song once with how often and how long, "artist" the same by artist. `playsFilter` narrows any of them.
    property string playsMode: ""
    property string playsFilter: ""
    function playParts(m) {
        const parts = String(m.t || "").split(" — ")
        return { artist: m.artist || (parts.length > 1 ? parts[0] : ""), track: m.track || (parts.length > 1 ? parts.slice(1).join(" — ") : String(m.t || "")) }
    }
    function playRows(list, mode, filter) {
        const want = String(filter || "").trim().toLowerCase()
        const plays = []
        for (let i = 0; i < (list || []).length; i++) {
            const p = playParts(list[i])
            if (want !== "" && (p.track + "\n" + p.artist).toLowerCase().indexOf(want) < 0) continue
            plays.push({ kind: "play", index: i, s: list[i].s, secs: Math.max(0, list[i].e - list[i].s), track: p.track, artist: p.artist,
                         again: i > 0 && list[i - 1].t === list[i].t })
        }
        if (mode === "song" || mode === "artist") {
            const by = {}, out = []
            for (const p of plays) {
                const key = mode === "song" ? p.track + "\n" + p.artist : p.artist
                if (!by[key]) { by[key] = { kind: "sum", track: mode === "song" ? p.track : (p.artist || "unknown artist"), artist: mode === "song" ? p.artist : "", n: 0, secs: 0, songs: {} }; out.push(by[key]) }
                by[key].n++
                by[key].secs += p.secs
                by[key].songs[p.track] = true
            }
            for (const r of out) { r.songs = Object.keys(r.songs).length; if (mode === "artist") r.artist = r.songs + (r.songs === 1 ? " song" : " songs") }
            out.sort((a, b) => b.n - a.n || b.secs - a.secs || a.track.localeCompare(b.track))
            return out
        }
        const out = []
        let hour = -1
        for (const p of plays) {
            const h = Math.floor(p.s / 3600)
            if (h !== hour) { hour = h; out.push({ kind: "hour", label: (h < 10 ? "0" : "") + h + ":00" }) }
            out.push(p)
        }
        return out
    }
    function playsTotal(list) { let n = 0; for (const m of list || []) n += Math.max(0, m.e - m.s); return n }

    property var viewRecord: ({ date: "", apps: [], music: [], notes: [] })
    readonly property var view: viewDate === today ? record : viewRecord
    readonly property var events: Agenda.on(dateOf(viewDate))
    function show(key) { viewDate = key; Agenda.refreshSoon() }
    function step(days) { const d = dateOf(viewDate); d.setDate(d.getDate() + days); show(dateKey(d)) }      // the days to come too: their checklist is set ahead (services/Duties.qml)
    FileView {
        id: dayFile
        path: root.viewDate !== root.today ? root.stateDir + "/" + root.viewDate + ".json" : ""
        printErrors: false
        watchChanges: !root.recorder                // the window follows what the shell forgets
        onFileChanged: reload()
        onLoaded: { try { const d = JSON.parse(text()); root.viewRecord = { date: d.date, apps: d.apps || [], music: d.music || [], notes: d.notes || [] } } catch (e) { root.viewRecord = { date: root.viewDate, apps: [], music: [], notes: [] } } }
        onLoadFailed: root.viewRecord = { date: root.viewDate, apps: [], music: [], notes: [] }
    }
    // the time in each application that day, most first: [{app, s}]
    // ---- "show me this day" from elsewhere (the bar's calendar): STRATA's window is a process of its own, so the day
    // asked for is left in a file it reads (and empties: the next opening is today again)
    function openDay(day) {
        if (Panels.hostKey === "strata") { show(day); return }
        asked.setText(String(day) + "\n")
        Panels.bring("strata")
    }
    FileView {
        id: asked
        path: root.stateDir + "/show-day"
        printErrors: false
        watchChanges: Panels.hostKey === "strata"
        onFileChanged: reload()
        onLoaded: {
            const day = text().trim()
            if (Panels.hostKey !== "strata" || !/^\d{4}-\d{2}-\d{2}$/.test(day)) return
            root.show(day)
            setText("")
        }
    }

    readonly property var appTotals: {
        const t = {}
        for (const a of (view.apps || [])) t[a.a] = (t[a.a] || 0) + Math.max(0, a.e - a.s)
        return Object.keys(t).map(k => ({ app: k, s: t[k] })).sort((x, y) => y.s - x.s)
    }
    readonly property int activeSecs: appTotals.reduce((n, a) => n + a.s, 0)
    // The applications as columns (the user, 2026-12-10: bars, not one mixed lane): the five with the most time have a
    // column each, in that order; whatever else was in front shares the last one. A column has one colour, the same in
    // the day's hours and in the totals beside them.
    readonly property int laneMax: 5
    readonly property var lanes: {
        const top = appTotals.slice(0, laneMax).map(a => ({ app: a.app, s: a.s, rest: false }))
        const rest = appTotals.slice(laneMax)
        if (rest.length) top.push({ app: rest.length === 1 ? rest[0].app : "other (" + rest.length + ")", s: rest.reduce((n, a) => n + a.s, 0), rest: rest.length > 1 })
        return top
    }
    function laneOf(app) { const i = appTotals.findIndex(a => a.app === app); return i < 0 ? 0 : Math.min(i, lanes.length - 1) }
    // A row's colour: the colours of rock layers (ochre, slate, terracotta, moss, sand; the user's pick for STRATA,
    // 2026-12-21: no rainbow, no violet), whatever the theme's accent is, toned for a dark or a light ground and apart
    // in lightness too, so they part without telling hues apart; what the rest shares is grey (and hatched where drawn).
    function laneColor(i) {
        const dark = ["#c8964a", "#7d93a3", "#c0694a", "#8a9a62", "#ddcfa8"]
        const light = ["#946420", "#4a6273", "#9a4529", "#5b6a36", "#7d6c43"]
        if (i >= dark.length || (lanes[i] && lanes[i].rest)) return Theme.fgDim
        return (Theme.lightInk ? dark : light)[i]
    }
    function isRest(i) { return !!(lanes[i] && lanes[i].rest) }

    // ---- the days around the shown one, in numbers (the month's shading, the week's rows): each day's file read once
    function totalsOfApps(apps) {
        const t = {}
        let n = 0
        for (const a of apps || []) { const d = Math.max(0, a.e - a.s); t[a.a] = (t[a.a] || 0) + d; n += d }
        return { total: n, apps: t }
    }
    readonly property var weekKeys: {
        const d = dateOf(viewDate)
        d.setDate(d.getDate() - (d.getDay() + 6) % 7)
        const out = []
        for (let i = 0; i < 7; i++) { out.push(dateKey(d)); d.setDate(d.getDate() + 1) }
        return out
    }
    readonly property var monthKeys: {
        const d = dateOf(viewDate), y = d.getFullYear(), m = d.getMonth(), out = []
        for (let i = 1; i <= new Date(y, m + 1, 0).getDate(); i++) out.push(dateKey(new Date(y, m, i)))
        return out
    }
    readonly property var statKeys: monthKeys.concat(weekKeys).filter((k, i, all) => all.indexOf(k) === i && k !== today && !!known[k])
    property var dayStats: ({})
    property string strataMode: "day"           // STRATA shows the "day" or the "week" (the strata mockup, 2026-12-21)
    function statsOf(k) { return k === today ? totalsOfApps(record.apps) : (dayStats[k] || { total: 0, apps: {} }) }
    Instantiator {
        model: root.statKeys
        delegate: FileView {
            required property string modelData
            path: root.stateDir + "/" + modelData + ".json"
            printErrors: false
            watchChanges: true
            onFileChanged: reload()
            onLoaded: { let d = {}; try { d = JSON.parse(text()) } catch (e) {} root.dayStats = Object.assign({}, root.dayStats, { [modelData]: root.totalsOfApps(d.apps) }) }
            onLoadFailed: root.dayStats = Object.assign({}, root.dayStats, { [modelData]: { total: 0, apps: {} } })
        }
    }
    // An application by the name people know it by (its menu entry), not its window class
    function appName(cls) {
        const c = String(cls || "")
        if (c.indexOf("other (") === 0) return c
        const e = DesktopEntries.byId(c) || DesktopEntries.heuristicLookup(c)
        if (e && e.name) return e.name
        const tail = c.indexOf(".") >= 0 ? c.split(".").pop() : c
        return tail.charAt(0).toUpperCase() + tail.slice(1)
    }
    // The day's spans as blocks one can read: an application's spans less than five minutes apart are one block
    // (leaving a window for a moment and coming back is not two sittings), each with its column.
    readonly property var blocks: {
        const by = {}
        for (const a of (view.apps || [])) (by[a.a] = by[a.a] || []).push(a)
        const out = []
        for (const app in by) {
            const list = by[app].slice().sort((x, y) => x.s - y.s)
            let cur = null
            for (const a of list) {
                if (cur && a.s - cur.e <= 300) cur.e = Math.max(cur.e, a.e)
                else { if (cur) out.push(cur); cur = { a: app, s: a.s, e: a.e, lane: laneOf(app) } }
            }
            if (cur) out.push(cur)
        }
        return out
    }
    // the hours worth showing: from the hour before the first thing of the day to the hour after the last
    readonly property int firstHour: {
        const starts = (view.apps || []).map(a => a.s).concat((view.music || []).map(m => m.s))
        return starts.length ? Math.max(0, Math.floor(Math.min(...starts) / 3600) - 1) : 8
    }
    readonly property int lastHour: {
        const ends = (view.apps || []).map(a => a.e).concat((view.music || []).map(m => m.e))
        const now = viewDate === today ? secs(new Date()) : 0
        return ends.length ? Math.min(24, Math.ceil(Math.max(now, ...ends) / 3600) + 1) : 20
    }

    // ------------------------------------------------------------------ your words for the day
    property string entry: ""
    property bool entryLoaded: false
    FileView {
        id: entryFile
        path: root.entryDir + "/" + root.viewDate + ".md"
        printErrors: false
        onLoaded: { root.entry = text(); root.entryLoaded = true }
        onLoadFailed: { root.entry = ""; root.entryLoaded = true }
        onPathChanged: root.entryLoaded = false
    }
    // saved a moment after the last key, to the day it was written for (showing another day meanwhile changes nothing)
    property string pendingEntry: ""
    property string pendingDate: ""
    function setEntry(t) {
        if (pendingDate !== "" && pendingDate !== viewDate) flushEntry()
        entry = t
        pendingEntry = t
        pendingDate = viewDate
        entrySave.restart()
    }
    function flushEntry() {
        entrySave.stop()
        if (pendingDate === "") return
        const text = pendingEntry, day = pendingDate
        pendingDate = ""
        entryDirMaker.then = () => {
            writer.path = root.entryDir + "/" + day + ".md"
            writer.setText(text)
            root.known = Object.assign({}, root.known, { [day]: true })
        }
        entryDirMaker.running = true
    }
    Process {
        id: entryDirMaker
        property var then: null
        command: ["mkdir", "-p", root.entryDir]
        onExited: { if (then) then(); then = null }
    }
    Timer { id: entrySave; interval: 800; onTriggered: root.flushEntry() }
    FileView { id: writer; printErrors: false }
    onViewDateChanged: flushEntry()

    // ------------------------------------------------------------------ the days that have something (the month's marks)
    property var known: ({})
    function scan() { list.running = true }
    Process {
        id: list
        command: ["sh", "-c", "ls -1 " + root.q(root.stateDir) + " " + root.q(root.entryDir) + " 2>/dev/null"]
        stdout: StdioCollector {
            onStreamFinished: {
                const k = {}
                for (const l of text.split("\n")) { const m = l.match(/^(\d{4}-\d{2}-\d{2})\.(json|md)$/); if (m) k[m[1]] = true }
                k[root.today] = k[root.today] || root.record.apps.length > 0
                root.known = k
            }
        }
    }
    Process {
        id: mkdir
        property var then: null
        onExited: { if (then) then(); then = null }
    }
    Component.onCompleted: {
        mkdir.command = ["mkdir", "-p", root.stateDir]
        mkdir.running = true
    }
}
