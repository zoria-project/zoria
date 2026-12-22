// Things.qml — one menu for the same thing wherever it is met (ROADMAP 214): a file, a link or a piece of text in a
// notification, the clipboard's history or the launcher. What it offers are STYX's rules (~/.config/zoria/styx.rules,
// asked through bin/zoria-helper styx, so also without the desktop filesystem); here each action gets its words and is
// done. Nothing runs before it is chosen, and NOX, when it is switched on for right clicks, is always the last.
// (No curly brace above the pragma: Quickshell stops looking for it at the first one.)
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config
import "when.js" as When

Singleton {
    id: root

    // ---- asking what can be done
    // open("text", x, y, screen, options): from: who it came from ("Ada"), said in a task; after: run before the action
    // (the launcher closes); more: entries of the place's own, put before the last group
    property var asked: null
    property var next: null
    function open(text, x, y, screen, options) {
        const t = String(text || "")
        if (t.trim() === "") return
        next = { text: t, x: x, y: y, screen: screen, options: options || {} }
        ask()
    }
    function ask() {
        if (asker.running || !next) return
        asked = next
        next = null
        asker.stdinEnabled = true
        asker.running = true
    }
    Process {
        id: asker
        command: [Quickshell.shellPath("bin/zoria-helper"), "styx", "--mount", ZoriaFs.mounted ? ZoriaFs.mountDir : ""]
        stdout: StdioCollector { id: answer }
        onStarted: { write(root.asked.text); stdinEnabled = false }
        onExited: {
            let thing = null
            try { thing = JSON.parse(answer.text) } catch (e) { console.warn("things: no answer from zoria-helper styx") }
            const a = root.asked
            root.asked = null
            if (thing && thing.items && !root.next) Menus.open(root.entries(thing, a.text, a.options), a.x, a.y, a.screen)
            Qt.callLater(root.ask)
        }
    }

    // ---- the entries
    readonly property var days: ["Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"]
    function dayName(d) {
        const now = new Date(), left = Math.round((d - new Date(now.getFullYear(), now.getMonth(), now.getDate())) / 86400000)
        return left === 0 ? "today" : left === 1 ? "tomorrow" : left < 7 ? days[d.getDay()] : Qt.formatDate(d, "d MMM")
    }
    function oneLine(text) { const t = String(text).trim().replace(/\s+/g, " "); return t.length > 200 ? t.slice(0, 199) + "…" : t }

    function entries(thing, text, options) {
        const file = thing.kind === "file", target = file ? thing.path : String(text).trim()
        const what = { kind: thing.kind, target: target, loc: thing.loc || "", line: thing.line || 0, dir: !!thing.dir, from: options.from || "" }
        const does = run => () => { if (options.after) options.after(); run() }
        const main = [], last = []
        let locket = false
        for (const item of thing.items) {
            if (item.action.startsWith("locket:")) { locket = true; continue }       // its own words, below
            if (item.action.startsWith("nox:")) {
                if (!Nox.offered("files")) continue
                last.push({ label: "Ask", hint: "NOX", run: does(() => act(item, what)) })
                if (file) last.push({ label: "Summarise", hint: "NOX", run: does(() => Nox.verb("summarise", target, what.dir)) })
                if (file && !what.dir) last.push({ label: "Rename by content", hint: "NOX", run: does(() => Nox.verb("rename", target, false)) })
                continue
            }
            const said = words(item, what)
            const entry = { label: said[0], hint: said[1], run: item.action === "hourglass:remind"
                ? () => remindMenu(what, options) : does(() => act(item, what)) }
            if (item.action === "clip:set") last.unshift(entry)
            else main.push(entry)
        }
        if (file) main.push(Icons.desktopPathAction(target))
        if (file && locket) {
            const own = Locket.fileMenu(target, what.dir, options.after)
            if (own.length) main.push({ label: Locket.isLocked(target) ? "Unlock or check…" : "Lock or sign…", hint: "LOCKET",
                run: () => Menus.open(own, Menus.x, Menus.y, Menus.screen) })
        }
        return main.length && last.length ? main.concat([null], last) : main.concat(last)
    }
    // an action's words, and whose it is (shown at the right)
    function words(item, what) {
        const a = item.action
        if (a === "weles:open") return [what.line > 0 ? "Open at line " + what.line : "Edit", "WELES"]
        if (a === "quicklook:open") return ["Quick look", ""]
        if (a === "open:file") return [what.dir ? "Open" : "Open with its program", what.dir ? "INDEX" : ""]
        if (a === "open:url") return ["Open", "Browser"]
        if (a === "index:show") return ["Show in folder", "INDEX"]
        if (a === "download:add") return ["Download", "SIPHON"]
        if (a === "raven:send") return ["Send…", "RAVEN"]
        if (a === "scribe:note") return ["Note", "SCRIBE"]
        if (a === "hourglass:remind") return ["Remind me…", "HOURGLASS"]
        if (a === "trawl:search") return ["Search the web", "TRAWL"]
        if (a === "clip:set") return [what.kind === "file" ? "Copy path" : "Copy", ""]
        if (a === "sonar:inspect") return ["Look in connections", "SONAR"]
        if (a === "sonar:stage") return ["Block…", "SONAR"]
        if (a === "strata:task") {
            const w = what.kind === "text" ? When.find(what.target, new Date()) : { day: null, at: "" }
            return ["Task: " + (w.day ? dayName(w.day) : "today") + (w.at ? " " + w.at : ""), "STRATA"]
        }
        const verb = item.verb === "default" ? "Open" : item.verb.charAt(0).toUpperCase() + item.verb.slice(1).replace(/[-_]/g, " ")
        return [verb, a.startsWith("port:") ? a.slice(5) : a.split(":")[0].toUpperCase()]
    }

    // ---- doing it
    function act(item, what) {
        const full = what.target + (item.action === "weles:open" ? what.loc : "")
        // a program reads that port (zoria styx): it gets the thing, through the desktop filesystem as always
        if (item.readers > 0 || item.action.startsWith("port:")) { route(item.verb, what.target + what.loc); return }
        // chosen by hand here: it waits in NOX for your words, as a chip
        if (item.action === "nox:attach") Nox.attachPath(what.target)
        else if (item.action === "nox:ask") Nox.attachText(what.from || (what.kind === "url" ? "link" : "text"), what.target)
        else if (item.action === "strata:task") task(what.kind, what.target, what.from)
        else if (item.action === "scribe:note") note(what.target, what.from)
        else ZoriaFs.runPlumb({ action: item.action, target: full, extra: "" })
    }
    property var routes: []
    function route(verb, target) { routes = routes.concat([[verb, target]]); router.go() }
    Process {
        id: router
        function go() {
            if (running || root.routes.length === 0) return
            command = [Quickshell.shellPath("bin/zoriafs"), "styx", "--mount", ZoriaFs.mountDir, "--verb", root.routes[0][0]]
            stdinEnabled = true
            running = true
        }
        onStarted: { write(root.routes[0][1]); stdinEnabled = false }
        onExited: { root.routes = root.routes.slice(1); Qt.callLater(go) }
    }

    function say(app, icon, title, body) { Quickshell.execDetached(["notify-send", "-a", app, "-i", icon, "--", title, body]) }

    // STRATA: a task on the day the text names, else today; a time in it is the task's
    function task(kind, target, from) {
        const w = kind === "text" ? When.find(target, new Date()) : { day: null, at: "" }
        const day = w.day || new Date(), key = Journal.dateKey(day)
        let id = ""
        if (kind === "file") id = Duties.addFileTask(target, key)
        else id = Duties.addTask((from ? oneLine(from) + ": " : "") + oneLine(target), key)
        if (id === "") return false
        if (w.at !== "") Duties.setAt(id, w.at)
        const t = Duties.tasks.find(x => x.id === id)
        say("STRATA", "appointment-new", "TASK // " + t.text, dayName(day) + (t.at ? " · " + t.at : ""))
        return true
    }
    // SCRIBE: a note of its own, named after the first words
    function note(text, from) {
        const first = String(text).trim().split("\n")[0].trim()
        const title = (from ? oneLine(from) + " · " : "") + (first.length > 48 ? first.slice(0, 47).trim() + "…" : first)
        Notes.keep(title, String(text).trim(), name => {
            if (name) say("SCRIBE", "document-new", "NOTE // " + name.replace(/\.md$/, ""), "in " + Notes.dir.replace(Quickshell.env("HOME"), "~"))
            else say("SCRIBE", "dialog-error", "NOTE NOT SAVED", "could not write in " + Notes.dir)
        })
    }
    // HOURGLASS: when? A time the text names comes first
    function times(text, now) {
        const list = [], w = When.find(text, now)
        const at = w.at !== "" ? When.moment(w.day || now, w.at) : w.day ? When.moment(w.day, "09:00") : null
        if (at && at > now) list.push([dayName(at) + " " + Qt.formatTime(at, "HH:mm"), at])
        list.push(["In 15 minutes", new Date(now.getTime() + 900000)], ["In 1 hour", new Date(now.getTime() + 3600000)])
        if (now.getHours() < 17) list.push(["This evening 18:00", When.moment(now, "18:00")])
        list.push(["Tomorrow 09:00", When.moment(new Date(now.getFullYear(), now.getMonth(), now.getDate() + 1), "09:00")])
        return list.map(t => ({ label: t[0].charAt(0).toUpperCase() + t[0].slice(1), at: t[1] }))
    }
    function remindMenu(what, options) {
        const text = what.kind === "text" ? what.target : ""
        Menus.open(times(text, new Date()).map(t => ({ label: t.label, run: () => {
            if (options.after) options.after()
            remind(what.target, what.from, t.at)
        } })), Menus.x, Menus.y, Menus.screen)
    }
    function remind(text, from, at) {
        const seconds = Math.ceil((at.getTime() - Date.now()) / 1000)
        const r = seconds > 0 ? Reminders.add(seconds + "s", (from ? oneLine(from) + ": " : "") + oneLine(text)) : null
        if (r) say("HOURGLASS", "appointment-new", "REMINDER // " + r.text, dayName(at) + " · " + Qt.formatTime(at, "HH:mm"))
        return !!r
    }

    // the links and paths in a text (services/when.js)
    function pieces(text) { return When.pieces(text) }
    // where a point of an item is on its screen: these windows sit at a corner, by their anchors and margins
    function onScreen(item, x, y) {
        const p = item.mapToItem(null, x, y), w = item.QsWindow.window
        if (!w || !w.screen || !w.anchors) return { x: p.x, y: p.y, screen: w ? w.screen : null }
        return { x: p.x + (w.anchors.left ? w.margins.left : w.anchors.right ? w.screen.width - w.width - w.margins.right : (w.screen.width - w.width) / 2),
                 y: p.y + (w.anchors.top ? w.margins.top : w.anchors.bottom ? w.screen.height - w.height - w.margins.bottom : (w.screen.height - w.height) / 2),
                 screen: w.screen }
    }
}
