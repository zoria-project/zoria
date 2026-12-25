// Duties.qml — STRATA's tasks and habits, with reminders (ROADMAP 59, the user's cut of it, 2026-12-10: "just tasks and
// habits with reminders"). One file, on this computer only: $XDG_STATE_HOME/zoria/strata/duties.json,
//   tasks:  (id, text, day: "YYYY-MM-DD" or "" for no day, at: "HH:MM" or "", done: the day it was done or "")
//   habits: (id, text, at: "HH:MM" or "", since: the day it began, checks: the days it was done, as keys)
//   reminded: what was already announced today ("id@day"), so that one thing is said once
// A task with a day shows on that day and, undone, on every day after it up to today; done, on the day it was done.
// A habit shows on every day since it began. A time written at the end of the text ("call the bank 14:30") is its
// time: at that time, undone, it is announced as a notification, by the shell (the panel's own process only shows).
// A task can be put on any day, the days to come too (the panel shows them; the month marks them); what came due while
// no one was logged in is said first thing at the next start, as missed.
// (No curly brace above the pragma: Quickshell stops looking for it at the first one.)
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property bool keeper: Panels.hostKey === ""          // the shell itself: it reminds
    property var tasks: []
    property var habits: []
    property var reminded: ({})
    property bool ready: false
    property string lastReminder: ""                              // for the tests and for scripts

    function uid() { return Date.now().toString(36) + Math.floor(Math.random() * 1296).toString(36) }
    function nowHm() { return Qt.formatTime(new Date(), "HH:mm") }
    // "water the plants 7:30" -> the text and the time; no time, no reminder
    function parse(raw) {
        const m = String(raw).trim().match(/^(.*?)[\s,@]+(\d{1,2})[:.](\d{2})$/)
        if (!m || Number(m[2]) > 23 || Number(m[3]) > 59 || m[1].trim() === "") return { text: String(raw).trim(), at: "" }
        return { text: m[1].trim(), at: (m[2].length < 2 ? "0" : "") + m[2] + ":" + m[3] }
    }

    function store() {
        file.setText(JSON.stringify({ tasks: tasks, habits: habits, reminded: reminded }, null, 1) + "\n")
        if (keeper) icsFile.setText(ics())
    }
    // The list as a calendar of the shell's own ($XDG_STATE_HOME/zoria/strata/tasks.ics), for a phone or another
    // calendar to read (synced by whatever syncs files): a task with a day is an event on it, at its time for 15 minutes
    // with an alarm, else all day; a habit with a time repeats daily from its first day. Done tasks are left out.
    function ics() {
        const esc = t => String(t).replace(/\\/g, "\\\\").replace(/[,;]/g, m => "\\" + m).replace(/\n/g, "\\n")
        const ymd = day => String(day).replace(/-/g, "")
        const hm = at => String(at).replace(":", "") + "00"
        const stamp = new Date().toISOString().replace(/[-:]/g, "").slice(0, 15) + "Z"
        const L = ["BEGIN:VCALENDAR", "VERSION:2.0", "PRODID:-//ZAIAC//STRATA//EN", "X-WR-CALNAME:STRATA"]
        const event = (id, text, start, extra) => {
            L.push("BEGIN:VEVENT", "UID:" + id + "@strata.zaiac", "DTSTAMP:" + stamp, "SUMMARY:" + esc(text))
            L.push.apply(L, start.concat(extra || []))
            L.push("END:VEVENT")
        }
        const alarm = ["BEGIN:VALARM", "ACTION:DISPLAY", "DESCRIPTION:Reminder", "TRIGGER:PT0S", "END:VALARM"]
        for (const t of tasks) {
            if (t.done || !t.day) continue
            if (t.at) event(t.id, t.text, ["DTSTART:" + ymd(t.day) + "T" + hm(t.at), "DURATION:PT15M"], alarm)
            else {
                const next = Journal.dateKey(new Date(Journal.dateOf(t.day).getTime() + 86400000 + 3600000))
                event(t.id, t.text, ["DTSTART;VALUE=DATE:" + ymd(t.day), "DTEND;VALUE=DATE:" + ymd(next)])
            }
        }
        for (const h of habits)
            if (h.at) event(h.id, h.text, ["DTSTART:" + ymd(h.since || Journal.today) + "T" + hm(h.at), "DURATION:PT15M", "RRULE:FREQ=DAILY"], alarm)
        L.push("END:VCALENDAR")
        return L.join("\r\n") + "\r\n"
    }
    function addTask(raw, day) {
        const p = parse(raw)
        if (p.text === "") return ""
        const t = { id: uid(), text: p.text, day: day || "", at: p.at, done: "", made: Journal.dateKey(new Date()) }
        tasks = tasks.concat([t])
        store()
        return t.id
    }
    function addHabit(raw) {
        const p = parse(raw)
        if (p.text === "") return ""
        const h = { id: uid(), text: p.text, at: p.at, since: Journal.today, checks: {} }
        habits = habits.concat([h])
        store()
        return h.id
    }
    // done or not done, as of `day` (a task: done that day; a habit: checked for that day)
    function toggle(id, day) {
        const d = day || Journal.today
        if (tasks.some(t => t.id === id)) tasks = tasks.map(t => t.id === id ? Object.assign({}, t, { done: t.done ? "" : d }) : t)
        else habits = habits.map(h => {
            if (h.id !== id) return h
            const c = Object.assign({}, h.checks)
            if (c[d]) delete c[d]; else c[d] = true
            return Object.assign({}, h, { checks: c })
        })
        store()
    }
    // A reminder as it is typed (the user, 2026-12-10: to the minute, the way a shell takes it): "+5", "+120" are minutes
    // from now; "22:40" (or 22.40, 2240, 9:05) is that time. Returns { at: "HH:MM", tomorrow: bool } or null.
    function when(raw) {
        const t = String(raw).trim()
        let m = t.match(/^\+\s*(\d{1,4})$/)
        if (m) {
            const now = new Date(), then = new Date(now.getTime() + Number(m[1]) * 60000)
            return { at: Qt.formatTime(then, "HH:mm"), tomorrow: Journal.dateKey(then) !== Journal.dateKey(now), day: Journal.dateKey(then) }
        }
        m = t.match(/^(\d{1,2})[:.]?(\d{2})$/)
        if (!m || Number(m[1]) > 23 || Number(m[2]) > 59) return null
        return { at: (m[1].length < 2 ? "0" : "") + m[1] + ":" + m[2], tomorrow: false, day: "" }
    }
    // set from what was typed; a task whose "+N" runs past midnight moves to the day it falls on
    function setWhen(id, raw) {
        const w = when(raw)
        if (!w) return false
        if (w.day !== "") tasks = tasks.map(t => t.id === id && t.day !== "" && !t.done ? Object.assign({}, t, { day: w.day }) : t)
        setAt(id, w.at)
        return true
    }
    // the reminder of a task or a habit: a time ("HH:MM"), or "" for none; set again, it may be said again today
    function setAt(id, at) {
        tasks = tasks.map(t => t.id === id ? Object.assign({}, t, { at: at }) : t)
        habits = habits.map(h => h.id === id ? Object.assign({}, h, { at: at }) : h)
        const r = Object.assign({}, reminded)
        for (const k in r) if (k.indexOf(id + "@") === 0) delete r[k]
        reminded = r
        store()
    }
    // a task about a file or a note (INDEX's and SCRIBE's "Remind Me of This…"): the task remembers it and opens it
    function setFile(id, path) {
        tasks = tasks.map(t => t.id === id ? Object.assign({}, t, { file: String(path || "") }) : t)
        store()
    }
    // a HOURGLASS countdown named after a task or habit (STRATA's TIMER)
    function startTimer(id, minutes) {
        const d = tasks.find(t => t.id === id) || habits.find(h => h.id === id)
        if (!d || !(minutes > 0)) return false
        return Timers.add(minutes * 60000, d.text, { duty: id }) !== null
    }
    // a countdown for a task ran out: the minutes are added to the task ("25 min" beside it)
    function addSpent(id, ms) {
        if (!tasks.some(t => t.id === id)) return
        tasks = tasks.map(t => t.id === id ? Object.assign({}, t, { spent: (t.spent || 0) + Math.round(ms / 60000) }) : t)
        store()
    }
    // a file dropped from a file manager (STRATA): a file:// address, the first of several
    function droppedPath(urls) {
        const u = String((urls && urls.length) ? urls[0] : "")
        if (!u.startsWith("file://")) return ""
        try { return decodeURIComponent(u.slice(7)) } catch (e) { return u.slice(7) }
    }
    // dropped on the list, not on a task: a task to look at it, on that day
    function addFileTask(path, day) {
        if (!path) return ""
        const id = addTask("Look at " + path.replace(/\/+$/, "").split("/").pop(), day)
        if (id !== "") setFile(id, path)
        return id
    }
    function openFile(id) {
        const t = tasks.find(x => x.id === id)
        if (!t || !t.file) return false
        Quickshell.execDetached(["xdg-open", t.file])
        return true
    }
    function remove(id) {
        tasks = tasks.filter(t => t.id !== id)
        habits = habits.filter(h => h.id !== id)
        store()
    }
    // what a day holds, in the order shown: open tasks (the late ones first), the habits, then what was done
    function tasksOn(day) {
        const today = Journal.today
        return tasks.filter(t => t.done ? t.done === day
                                 : t.day === "" ? day === today
                                 : t.day === day || (t.day < day && day <= today))
                    .sort((a, b) => (a.done !== "") - (b.done !== "") || String(a.day).localeCompare(String(b.day)) || String(a.at || "99").localeCompare(String(b.at || "99")))
    }
    function habitsOn(day) { return habits.filter(h => h.since <= day) }
    function late(t, day) { return !t.done && t.day !== "" && t.day < day }
    // days in a row up to `day` (a day not yet checked does not break the run that reaches yesterday)
    function run(h, day) {
        const d = Journal.dateOf(day)
        let n = 0
        if (!h.checks[day]) d.setDate(d.getDate() - 1)
        while (h.checks[Journal.dateKey(d)]) { n++; d.setDate(d.getDate() - 1) }
        return n
    }
    // "3 things today": for the lock screens and the greetings; the shell writes it to a file the lock screen of the
    // compositor (hyprlock) reads with a command, so that one needs no shell running
    readonly property string todayLine: {
        tasks; habits
        const n = ready ? openCount(Journal.today) : 0
        return n === 0 ? "" : n === 1 ? "1 thing today" : n + " things today"
    }
    onTodayLineChanged: if (keeper && ready) todayFile.setText(todayLine === "" ? "" : todayLine + "\n")
    function openCount(day) { return tasksOn(day).filter(t => !t.done).length + habitsOn(day).filter(h => !h.checks[day]).length }

    // ---- reminders: what has a time, is due and undone, once
    function remind() {
        if (!keeper || !ready || !Config.journalReminders) return
        const today = Journal.dateKey(new Date()), now = nowHm()
        const due = []
        // A task with a time: when the time has come, today or on a day already gone (the computer was off, no one was
        // logged in: it is the first thing said at the next start). A task put ahead on a day, without a time: said
        // once that day has come. A habit: at its time, while it is not ticked today.
        const dayName = k => Qt.formatDate(Journal.dateOf(k), "d MMM")
        for (const t of tasks) {
            if (t.done || t.day === "") continue
            if (t.at !== "" && (t.day < today || (t.day === today && t.at <= now)))
                due.push({ id: t.id, text: t.text, kind: "TASK", note: t.day < today ? "missed: was for " + dayName(t.day) + ", " + t.at : t.at })
            else if (t.at === "" && t.day <= today && (t.made || t.day) < t.day)
                due.push({ id: t.id, text: t.text, kind: "TASK", note: t.day < today ? "missed: was for " + dayName(t.day) : "for today" })
        }
        for (const h of habits) if (h.at !== "" && h.at <= now && !h.checks[today] && h.since <= today)
            due.push({ id: h.id, text: h.text, kind: "HABIT", note: h.at + "  ·  " + run(h, today) + " days in a row" })
        const said = {}
        let changed = false
        for (const k in reminded) if (k.endsWith("@" + today)) said[k] = true; else changed = true      // yesterday's are forgotten
        for (const d of due) {
            const k = d.id + "@" + today
            if (said[k]) continue
            said[k] = true
            changed = true
            lastReminder = d.kind + " " + d.text
            Quickshell.execDetached(["notify-send", "-a", "STRATA", "-i", "appointment-soon", Theme.head(d.kind + " // " + d.text), d.note])
        }
        if (changed) { reminded = said; store() }
    }
    Timer { interval: 20000; running: root.keeper && root.ready && Config.journalReminders; repeat: true; triggeredOnStart: true; onTriggered: root.remind() }

    // no file yet (nothing was ever put on the list) is ready too: a file that is not there may say nothing at all
    Timer { interval: 1500; running: !root.ready; onTriggered: root.ready = true }
    FileView { id: icsFile; path: Journal.stateDir + "/tasks.ics"; printErrors: false }
    FileView { id: todayFile; path: Journal.stateDir + "/today"; printErrors: false }
    FileView {
        id: file
        path: Journal.stateDir + "/duties.json"
        printErrors: false
        watchChanges: true
        onFileChanged: reload()
        onLoaded: {
            try {
                const d = JSON.parse(text())
                root.tasks = Array.isArray(d.tasks) ? d.tasks : []
                root.habits = Array.isArray(d.habits) ? d.habits.map(h => Object.assign({ checks: {}, at: "", since: "" }, h)) : []
                root.reminded = d.reminded || {}
            } catch (e) {}
            root.ready = true
        }
        onLoadFailed: root.ready = true
    }
}
