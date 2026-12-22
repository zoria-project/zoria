// DesktopMd.qml — the desktop as NOX reads it (PRESETS D40): a short markdown page made fresh for each request (Nox.send):
// the time, the workspaces, the windows, the critical warnings, the last notifications and what is playing, then the
// actions the agent may ask for, as a ```zoria``` block of ids. An action runs only after the user's click in the panel
// (the engine asks), and only from this list: never a shell command (`cmd:`), the session (lock, log out), a reload, a
// recording, or the shell's internal gestures. Nothing here is sent anywhere but to the local engine.
pragma Singleton
import QtQuick
import Quickshell
import qs.config

Singleton {
    id: root

    // what an action id may not start with or be: shell commands, the session, a reload, recordings, gestures, NOX itself
    readonly property var refused: ["cmd:", "rec:", "switch:", "fkey:", "nox:", "ui:session", "ui:reload", "ui:winmenu", "bug:report"]
    readonly property var actions: {
        const out = Shortcuts.actions.filter(a => !refused.some(r => a.id === r || a.id.startsWith(r)))
        for (let n = 1; n <= KWin.count; n++) out.push({ id: "workspace:" + n, label: "go to workspace " + n })
        return out
    }
    // Two kinds of action are made on the spot, for the desktop agent (ROADMAP 25): one on a window of the list this page
    // last showed (window:focus:N, window:minimize:N, window:close:N; N is its number there), and starting an installed
    // application by its desktop id (launch:firefox). Nothing else: no command line, no arguments.
    property var shown: []                 // the windows as last listed, in that order
    function windowOf(id) {
        const m = String(id).match(/^window:(focus|minimize|close):(\d+)$/)
        if (!m) return null
        const n = parseInt(m[2], 10)
        return n >= 1 && n <= shown.length ? { verb: m[1], win: shown[n - 1], n: n } : null
    }
    function appOf(id) {
        if (!String(id).startsWith("launch:")) return null
        const want = String(id).slice(7).trim().toLowerCase().replace(/\.desktop$/, "")
        if (want === "" || /[\s\/;|&$`<>]/.test(want)) return null
        const apps = DesktopEntries.applications.values || []
        return apps.find(a => String(a.id).toLowerCase() === want) || apps.find(a => String(a.name).toLowerCase() === want) || null
    }
    // ROADMAP 76: a task on STRATA's checklist from what NOX was asked to remember (task:WORDS, task:tomorrow WORDS, a
    // time at the end reminds). Offered only while STRATA may talk to NOX (Settings → NOX: in STRATA); like every action
    // it runs only after the user's click, so a task is made only when asked and approved.
    function taskOf(id) {
        if (!String(id).startsWith("task:") || !Config.noxInStrata) return null
        let text = String(id).slice(5).trim(), tomorrow = false
        const m = text.match(/^(tomorrow|jutro)\s+(.*)$/i)
        if (m) { tomorrow = true; text = m[2].trim() }
        if (text === "" || text.length > 200 || /[\r\n`]/.test(text)) return null
        const day = new Date()
        if (tomorrow) day.setDate(day.getDate() + 1)
        return { raw: text, day: Journal.dateKey(day), tomorrow: tomorrow, parsed: Duties.parse(text) }
    }
    function allows(id) { return actions.some(a => a.id === id) || !!windowOf(id) || !!appOf(id) || !!taskOf(id) }
    function label(id) {
        const w = windowOf(id)
        if (w) return w.verb + " window " + w.n + " (" + (w.win.app || "?") + (w.win.title ? " — " + w.win.title : "") + ")"
        const app = appOf(id)
        if (app) return "start " + app.name
        const t = taskOf(id)
        if (t) return "put on the checklist: " + t.parsed.text + " (" + (t.tomorrow ? "tomorrow" : "today") + (t.parsed.at ? " · " + t.parsed.at : "") + ")"
        const a = actions.find(x => x.id === id); return a ? a.label : id
    }
    function run(id) {
        if (!allows(id)) return false
        const w = windowOf(id), app = w ? null : appOf(id), task = w || app ? null : taskOf(id)
        if (task) return Duties.addTask(task.raw, task.day) !== ""
        if (w) {
            if (w.verb === "focus") Windows.activate(w.win.id)
            else if (w.verb === "minimize") Windows.minimize(w.win.id)
            else Windows.closeWindow(w.win.id)
        } else if (app) AppStart.run(app)
        else if (id.startsWith("workspace:")) KWin.switchTo(parseInt(id.slice(10), 10))
        else Shortcuts.run(id)
        return true
    }

    function line(s) { return String(s || "").replace(/[\r\n]+/g, " ").trim() }
    function text() {
        const out = []
        out.push("# desktop · " + Qt.formatDateTime(new Date(), "yyyy-MM-dd HH:mm") + " · " + Compositor.backend)
        out.push("")
        out.push("## workspaces")
        out.push("- " + KWin.current + " of " + KWin.count + " in front")
        out.push("")
        out.push("## windows")
        const wins = Windows.byRecency(Windows.windows)
        if (wins.length === 0) out.push("- (none)")
        const listed = []
        for (const w of wins.slice(0, 20)) {
            const id = w && w.id !== undefined ? w.id : w                   // KDE: the list holds ids
            const native = id && typeof id === "object"
            const title = line(native ? id.title : (Windows.titles[id] || ""))
            // the app id as ZORIAFS's win/index has it, and the window's id there
            const app = line((native ? id.appId : "") || (w && w.cls) || Windows.classes[id] || "")
            const fsId = ZoriaFs.winIds && ZoriaFs.winIds.has(id) ? ZoriaFs.winIds.get(id) : ""
            listed.push({ id: id, app: app, title: title })
            out.push(listed.length + ". [" + (id === Windows.activeId ? "x" : " ") + "] " + (app || "?") + (title ? " — \"" + title + "\"" : "")
                     + (Windows.isMinimized(id) ? " (minimized)" : "") + (fsId ? " · win/" + fsId : ""))
        }
        shown = listed
        out.push("")
        out.push("## warnings")
        if (Alerts.active.length === 0) out.push("- (none)")
        for (const a of Alerts.active) out.push("- " + line(a.title) + ": " + line(a.text) + (Alerts.acknowledged[a.key] ? " (acknowledged)" : ""))
        out.push("")
        out.push("## notifications" + (Notifs.dnd ? " (do not disturb)" : ""))
        const notes = Notifs.history.slice(-5).reverse()
        if (notes.length === 0) out.push("- (none)")
        for (const n of notes) out.push("- " + line(n.appName || "?") + ": " + line(n.summary) + (n.body ? " — " + line(n.body).slice(0, 120) : ""))
        if (Media.hasTrack) {
            out.push("")
            out.push("## playing")
            out.push("- " + line(Media.label) + (Media.playing ? "" : " (paused)"))
        }
        if (Config.noxInStrata && Duties.ready) {
            // what is on today (ROADMAP 76): STRATA's checklist and the calendar's events, so "what is on today" is answered
            const today = Journal.today, now = new Date()
            out.push("")
            out.push("## today (STRATA's checklist and the calendar)")
            const tasks = Duties.tasksOn(today), habits = Duties.habitsOn(today), events = Agenda.on(now)
            if (tasks.length + habits.length + events.length === 0) out.push("- (nothing)")
            for (const e of events)
                out.push("- event: " + line(e.summary || e.title || "?") + " · " + (e.allDay ? "all day" : Qt.formatTime(e.start, "HH:mm") + "–" + Qt.formatTime(e.end, "HH:mm"))
                         + (e.location ? " · " + line(e.location) : ""))
            for (const t of tasks)
                out.push("- [" + (t.done ? "x" : " ") + "] task: " + line(t.text) + (t.at ? " · " + t.at : "") + (Duties.late(t, today) ? " (late, from " + t.day + ")" : ""))
            for (const h of habits)
                out.push("- [" + (h.checks[today] ? "x" : " ") + "] habit: " + line(h.text) + (h.at ? " · " + h.at : ""))
        }
        out.push("")
        out.push("## actions you may ask for (the user approves each)")
        out.push("```zoria")
        for (const a of actions) out.push(a.id + "  # " + a.label)
        out.push("window:focus:N  # bring window N of the list above to the front (also window:minimize:N, window:close:N)")
        out.push("launch:ID  # start an installed application by its id, for example launch:firefox")
        if (Config.noxInStrata)
            out.push("task:WORDS  # only when the user asks you to remember something: a task on today's checklist; task:tomorrow WORDS for tomorrow; a time at the end (WORDS 14:30) reminds")
        out.push("```")
        return out.join("\n") + "\n"
    }
}
