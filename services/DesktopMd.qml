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
    // The look (the user, 2026-12-25: asked for a new theme, NOX could only step to the next one): colours that are there by
    // their name (theme:GRUVBOX), a whole preset by its name (preset:HALCYON), new colours made of a few (palette:NAME bg=#..
    // fg=#.. accent=#.., services/palette.js), and one step back (theme:undo, preset:undo).
    function lookOf(id) {
        const m = String(id).match(/^(theme|preset|palette):\s*(.+)$/)
        if (!m) return null
        const kind = m[1], what = m[2].trim()
        if (kind === "palette") { const p = Themes.composed(what); return p ? { kind: kind, name: p.name, colors: p.colors, moved: p.moved, dark: p.dark } : null }
        if (what === "undo") {
            if (kind === "theme") return Themes.before ? { kind: kind, undo: true, name: Themes.before.current, colors: Themes.before.values, moved: [] } : null
            return Settings.presetHistory.length > 0 ? { kind: kind, undo: true, name: Settings.presetHistory[0]["config.presetName"] || "", colors: null, moved: [] } : null
        }
        if (kind === "theme") { const p = Themes.pack(what); return p ? { kind: kind, name: p.name, colors: p.colors, moved: [] } : null }
        const p = Settings.presets.find(x => x.name.toUpperCase() === what.toUpperCase())
        const pack = p ? Themes.packs.find(x => x.name === p.name) : null
        return p ? { kind: kind, name: p.name, colors: pack ? pack.colors : null, moved: [], preset: p } : null
    }
    function lookLabel(l) {
        if (l.undo) return l.kind === "theme" ? "put the colours back as they were" + (l.name ? ": " + l.name : "") : "go back to the look before" + (l.name ? ": " + l.name : "")
        return l.kind === "palette" ? "dress the desktop in new colours: " + l.name : l.kind === "theme" ? "dress the desktop in the colours of " + l.name : "change the whole look to " + l.name
    }
    // for the card that asks: what it would look like, as JSON; nothing for any other action
    function look(id) {
        const l = lookOf(id)
        return l ? JSON.stringify({ kind: l.kind, name: l.name, undo: !!l.undo, moved: l.moved, colors: l.colors }) : ""
    }
    function runLook(l) {
        if (l.kind === "preset") {
            if (l.undo) return Settings.revertPreset() !== false
            Settings.applyPreset(l.preset)
            return true
        }
        if (l.undo) return Themes.undo()
        Themes.remember()
        if (l.kind === "palette") Themes.wearNew(l); else Themes.apply(l.name)
        return true
    }
    // The desktop's other parts (the user, 2026-12-25: "ekspozycje innych systemów zorii"): a timer (timer:25m tea, timer:stop
    // tea), the sound (volume:40, volume:+10, volume:mute), the player (media:play, media:pause) and SIPHON (download:https://..).
    // LOCKET and RAVEN are not here on purpose: no secret goes to a model, and nothing leaves this computer by its hand.
    function partOf(id) {
        const m = String(id).match(/^(timer|volume|media|download):\s*(.+)$/)
        if (!m || /[\r\n`]/.test(m[2])) return null
        const kind = m[1], what = m[2].trim()
        if (kind === "timer") {
            const stop = what.match(/^stop\s+(.+)$/i)
            if (stop) {
                const t = Timers.timers.find(x => String(x.label || "").toLowerCase() === stop[1].toLowerCase() || String(x.id) === stop[1])
                return t ? { say: "stop the timer " + (t.label || t.id), go: () => Timers.remove(t) } : null
            }
            const at = what.indexOf(" "), time = at < 0 ? what : what.slice(0, at), name = at < 0 ? "" : what.slice(at + 1).trim().slice(0, 60)
            return Timers.parseDuration(time) > 0 ? { say: "start a timer: " + time + (name ? ", " + name : ""), go: () => Timers.addText(time, name) } : null
        }
        if (kind === "volume") {
            if (!Audio.ready) return null
            if (what === "mute" || what === "unmute") return { say: what + " the sound", go: () => { if (Audio.muted !== (what === "mute")) Audio.toggleMute() } }
            const n = what.match(/^([+-]?)(\d{1,3})%?$/)
            if (!n || (n[1] === "" && Number(n[2]) > 100)) return null
            const now = Math.round(Audio.volume * 100), to = Math.max(0, Math.min(100, n[1] === "" ? Number(n[2]) : now + Number(n[1] + n[2])))
            return { say: "set the volume to " + to + "% (it is " + now + "%)", go: () => Audio.setVolume(to / 100) }
        }
        if (kind === "media") {
            if (!Media.active || (what !== "play" && what !== "pause")) return null
            return { say: (what === "play" ? "play" : "pause") + (Media.hasTrack ? ": " + line(Media.label) : " the music"), go: () => { if (Media.playing !== (what === "play")) Media.toggle() } }
        }
        return /^(https?:\/\/|magnet:)\S+$/i.test(what) ? { say: "download with SIPHON: " + what, go: () => Downloads.add(what, "auto") } : null
    }

    // What it may read without asking, a part at a time (nox tell WHAT): what the page above has no room for. A part whose
    // switch is off (Settings → NOX) is not offered and says nothing.
    readonly property var parts: ["system", "sound", "timers", "downloads"].concat(Config.noxInStrata ? ["today", "calendar"] : []).concat(Config.noxInSonar ? ["network"] : [])
    function tell(what) {
        if (!parts.includes(what)) return ""
        const pct = v => Math.round(v * 100) + "%"
        const list = (items, none) => items.length ? items.join("\n") : "(" + none + ")"
        switch (what) {
        case "system": return list([
            "cpu " + pct(SysMon.cpu) + ", load " + SysMon.load + (SysMon.temp > 0 ? ", " + Math.round(SysMon.temp) + " °C" : ""),
            "memory " + pct(SysMon.mem) + ": " + SysMon.fmtBytes(SysMon.memUsed) + " of " + SysMon.fmtBytes(SysMon.memTotal) + ", swap " + pct(SysMon.swap),
            "disk " + pct(SysMon.disk) + ": " + SysMon.fmtBytes(SysMon.diskUsed) + " of " + SysMon.fmtBytes(SysMon.diskTotal),
            "up " + SysMon.fmtUptime(SysMon.uptime)
        ].concat(SysMon.gpu >= 0 ? ["graphics " + pct(SysMon.gpu)] : []).concat(SysMon.batPct >= 0 ? ["battery " + SysMon.batPct + "%, " + SysMon.batStatus] : []), "nothing")
        case "sound": return list([Audio.ready ? "volume " + pct(Audio.volume) + (Audio.muted ? ", muted" : "") : "no output",
            Audio.micReady ? "microphone " + pct(Audio.micVolume) + (Audio.micMuted ? ", muted" : "") : "no microphone"]
            .concat(Audio.sinks.map(n => "output: " + line(Audio.label(n)) + (Audio.sink && n.id === Audio.sink.id ? " (in use)" : "")))
            .concat(Audio.streams.map(n => "plays: " + line(Audio.label(n)))), "nothing")
        case "timers": return list(Timers.timers.map(t => line(t.label) + ": " + (t.done ? "ended" : Timers.fmt(Timers.remaining(t)) + " left" + (t.paused ? ", paused" : ""))), "no timers")
        case "downloads": return list(Downloads.jobs.slice(-20).map(j => line(j.title || j.url) + ": " + j.status + (j.status === "running" && j.pct >= 0 ? " " + pct(j.pct) : "")), "no downloads")
        case "today": {
            const t = {}
            for (const a of (Journal.record.apps || [])) t[a.a] = (t[a.a] || 0) + Math.max(0, a.e - a.s)
            return list(Object.keys(t).sort((x, y) => t[y] - t[x]).slice(0, 15).map(k => line(k) + ": " + Math.round(t[k] / 60) + " min in front"), "nothing recorded today")
        }
        case "calendar": return list(Agenda.upcoming(12).map(e => Agenda.when(e) + " · " + line(e.summary || e.title || "?")), "nothing ahead")
        case "network": return !Sonar.ready ? "(not looked at yet: panel:net opens it, then ask again)" : list(Sonar.hosts.slice(0, 40).map(h => line(h.prog) + " talks to " + line(h.host || h.ip))
            .concat(Sonar.listen.slice(0, 25).map(l => line(l.prog || "?") + " listens on " + l.port + "/" + (l.proto || "tcp"))), "no connections")
        }
        return ""
    }

    function allows(id) { return actions.some(a => a.id === id) || !!windowOf(id) || !!appOf(id) || !!lookOf(id) || !!partOf(id) || !!taskOf(id) }
    function label(id) {
        const w = windowOf(id)
        if (w) return w.verb + " window " + w.n + " (" + (w.win.app || "?") + (w.win.title ? " — " + w.win.title : "") + ")"
        const app = appOf(id)
        if (app) return "start " + app.name
        const l = actions.some(a => a.id === id) ? null : lookOf(id)
        if (l) return lookLabel(l)
        const part = actions.some(a => a.id === id) ? null : partOf(id)
        if (part) return part.say
        const t = taskOf(id)
        if (t) return "put on the checklist: " + t.parsed.text + " (" + (t.tomorrow ? "tomorrow" : "today") + (t.parsed.at ? " · " + t.parsed.at : "") + ")"
        const a = actions.find(x => x.id === id); return a ? a.label : id
    }
    function run(id) {
        if (!allows(id)) return false
        const l = actions.some(a => a.id === id) ? null : lookOf(id)
        if (l) return runLook(l)
        const part = actions.some(a => a.id === id) ? null : partOf(id)
        if (part) { part.go(); return true }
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
        out.push("## look")
        out.push("- preset " + (Config.presetName || "(your own)") + ", colours " + (Themes.current || "of the preset"))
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
        // the names after "one of:" are what NOX's own tools offer to choose from (vendor/nox/src/desktop.hpp reads them)
        out.push("theme:NAME  # wear colours that are there already, by name, one of: " + Themes.names.join(", "))
        out.push("preset:NAME  # change the whole look (shapes, icons, colours), one of: " + Settings.presets.map(p => p.name).join(", "))
        out.push("palette:NAME bg=#RRGGBB fg=#RRGGBB accent=#RRGGBB  # make NEW colours, wear them and keep them under NAME; critical= and amber= too if you like, the rest is worked out")
        out.push("timer:TIME NAME  # start a timer, for example timer:25m tea; timer:stop NAME ends one")
        out.push("volume:N  # the sound: 0 to 100, +10, -10, mute or unmute")
        if (Media.active) out.push("media:play  # play"), out.push("media:pause  # pause")
        out.push("download:URL  # fetch a film, a file or a torrent with SIPHON")
        out.push("tell:PART  # read more about the desktop, no approval needed, one of: " + parts.join(", "))
        if (Themes.before) out.push("theme:undo  # put the colours back as they were")
        if (Settings.presetHistory.length > 0) out.push("preset:undo  # go back to the look before the last preset")
        if (Config.noxInStrata)
            out.push("task:WORDS  # only when the user asks you to remember something: a task on today's checklist; task:tomorrow WORDS for tomorrow; a time at the end (WORDS 14:30) reminds")
        out.push("```")
        return out.join("\n") + "\n"
    }
}
