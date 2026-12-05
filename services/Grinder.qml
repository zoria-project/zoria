// Grinder.qml — the beat machine (revish-helper grinder, tools/helper/grinder.cpp) behind the GRINDER panel and the launcher's >grinder command.
// Holds the script files, the running loop, and what the engine makes of the script (`song`: every pattern resolved
// for every bar, the mixer state, sample waveforms and errors; revish-helper grinder grid). Edits from the panel are plain text
// changes to the script, worked out from the line numbers the engine reports, so the script stays the one truth.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string home: Quickshell.env("HOME") || "~"
    readonly property string dir: Quickshell.env("REVISH_GRINDER_DIR") || (home + "/Music/grinder")
    readonly property string helper: Quickshell.shellPath("bin/revish-helper")            // GRINDER itself (tools/helper/grinder.cpp)

    property var files: []
    property string file: ""
    property string text: ""
    property bool dirty: false             // the editor has unsaved changes
    property bool running: false
    property var log: []
    property string status: ""
    property var song: null                // the grid of the saved script (revish-helper grinder grid)
    property var waiting: []               // grid edits waiting for a `song` that describes the saved text
    property bool stale: false             // a save or reload is not in `song` yet

    // where the loop is: the player queues a line per bar ahead of time, saying when that bar will be heard
    property var ticks: []                 // [{ bar, at, ms }], oldest first
    function playing(now) {
        let cur = null
        for (const t of ticks) if (t.at <= now) cur = t
        return cur
    }

    function sh(cmd) { return ["sh", "-c", cmd] }
    function q(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'" }
    function say(line) {
        log = log.concat([line]).slice(-200)
    }
    function short(p) { return String(p).replace(home, "~") }

    // ---------------------------------------------------------------- files
    function refresh() { if (!lsProc.running) lsProc.running = true }

    function open(path) {
        file = path
        dirty = false
        song = null
        reader.path = ""
        reader.path = path
    }
    function create(name) {
        const n = String(name || "beat").replace(/[^\w.\-]/g, "_").replace(/\.gr$/, "") + ".gr"
        const path = dir + "/" + n
        newProc.command = sh("mkdir -p " + q(dir) + " && [ -f " + q(path) + " ] || " + q(helper) + " grinder demo > " + q(path))
        newProc.pending = path
        newProc.running = true
    }
    function save(newText) {
        if (file === "") return
        text = newText
        writer.path = file
        writer.setText(newText)
        dirty = false
        regrid()
    }
    // Run `fn` once `song` describes the saved script. Grid edits use its line numbers and its resolved bars, so two
    // quick clicks must not both start from the same old song: one waiting edit runs per fresh song (each edit saves,
    // which makes the next one).
    function whenFresh(fn) {
        if (stale || waiting.length) waiting = waiting.concat([fn])
        else fn()
    }

    // ---------------------------------------------------------------- the engine's view of the script
    function regrid() {
        if (file === "") return
        stale = true
        if (gridProc.running) { gridProc.again = true; return }
        gridProc.command = [helper, "grinder", "grid", file]
        gridProc.running = true
    }
    readonly property int steps: song ? song.steps : 16
    readonly property real bpm: song ? song.bpm : 180
    readonly property int bars: song ? song.bars : 4
    readonly property var rows: song ? song.rows : []
    readonly property var errors: song ? song.errors : []
    // a song: the groundwork (index 0, "main") and its sections, and the order they play in
    readonly property var sections: song ? song.sections : []
    readonly property var order: song ? song.song : []
    readonly property bool isSong: song ? song.isSong : false
    function sectionAt(i) { return sections[i] || sections[0] || null }
    function sectionIndex(name) { const i = sections.findIndex(s => (s.name || "main") === name); return i < 0 ? 0 : i }
    function rowIn(si, name) { const s = sectionAt(si); return s ? s.rows.find(r => r.name === name) || null : null }
    function row(name) { return rowIn(0, name) }
    function clock(sec) { const m = Math.floor(sec / 60), s = Math.round(sec % 60); return m + ":" + (s < 10 ? "0" : "") + s }

    // ---------------------------------------------------------------- transport
    // "song" plays the arrangement round and round; "section" loops one section (loopName; "main" = the groundwork)
    property string mode: "song"
    property string loopName: "main"
    function play() {
        if (file === "") return
        stop()
        log = []
        proc.command = [helper, "grinder", "watch", file, "--ticks", "--control"].concat(mode === "section" ? ["--section", loopName] : [])
        proc.running = true
        running = true
        status = "playing · a save takes over at the next bar"
    }
    // switch what plays; a running loop takes it at the next bar
    function setMode(m, name) {
        mode = m
        if (name !== undefined) loopName = name || "main"
        if (running) proc.write(mode === "section" ? "section " + loopName + "\n" : "song\n")
    }
    function stop() {
        if (proc.running) proc.running = false
        running = false
        ticks = []
        status = "stopped"
    }
    function toggle() { running ? stop() : play() }

    function render() {
        if (file === "") return
        const out = file.replace(/\.gr$/, "") + ".wav"
        renderProc.done = "rendered → " + short(out)
        renderProc.command = [helper, "grinder", "render", file, "-o", out]
        renderProc.running = true
        status = "rendering…"
    }
    function stems() {
        if (file === "") return
        const out = file.replace(/\.gr$/, "") + "-stems"
        renderProc.done = "stems → " + short(out) + "/"
        renderProc.command = [helper, "grinder", "stems", file, "-o", out]
        renderProc.running = true
        status = "writing stems…"
    }

    // ---------------------------------------------------------------- command line (launcher: >grinder …)
    function notify(title, body) {
        Quickshell.execDetached(["notify-send", "-a", "GRINDER", "-i", "audio-x-generic", String(title), String(body || "")])
    }
    function path(name) {
        if (!name) return file
        let n = String(name).trim()
        if (n.startsWith("~/")) n = home + n.slice(1)
        if (n.startsWith("/")) return n
        if (!n.endsWith(".gr")) n += ".gr"
        return dir + "/" + n
    }
    // the script in the panel; >grinder term opens it in $EDITOR in a terminal instead
    function edit(p) {
        if (p) open(p)
        Panels.setOpen("beat", true)
    }
    function editInTerminal(p) {
        const f = p || file
        if (f === "") return
        Quickshell.execDetached([Config.terminal, "-e", "sh", "-c", "${EDITOR:-${VISUAL:-nano}} " + q(f)])
    }
    // one line from the launcher: "play", "stop", "new acid", "bpm 220", …
    function command(line) {
        const parts = String(line || "").trim().split(/\s+/).filter(x => x !== "")
        const verb = (parts.shift() || "play").toLowerCase()
        const rest = parts.join(" ")
        switch (verb) {
        case "play": case "run": case "start":
            if (rest !== "") open(path(rest))
            play()
            notify("playing", short(rest !== "" ? path(rest) : file) + "  ·  saves take over at the next bar")
            break
        case "stop": case "kill":
            stop(); notify("stopped", "")
            break
        case "toggle":
            toggle(); notify(running ? "playing" : "stopped", short(file))
            break
        case "render": case "wav":
            if (rest !== "") open(path(rest))
            render(); notify("rendering", "→ " + short(file.replace(/\.gr$/, ".wav")))
            break
        case "stems":
            if (rest !== "") open(path(rest))
            stems(); notify("stems", "→ " + short(file.replace(/\.gr$/, "-stems/")))
            break
        case "edit": case "open":
            edit(rest !== "" ? path(rest) : "")
            break
        case "term":
            editInTerminal(rest !== "" ? path(rest) : file)
            break
        case "new":
            if (rest === "") { notify("new", "give it a name: >grinder new acid"); break }
            create(rest)
            Panels.setOpen("beat", true)
            break
        case "ls": case "list":
            notify("scripts", files.length === 0 ? "none yet — >grinder new <name>"
                : files.map(f => f.replace(dir + "/", "")).join("\n"))
            break
        case "bpm": case "steps": case "bars": case "swing": case "seed":
            if (file === "" || rest === "") { notify(verb, "usage: >grinder " + verb + " <value>"); break }
            save(setValue(text, verb, rest))
            notify(verb + " " + rest, short(file) + (running ? "  ·  live" : ""))
            break
        case "demo":
            create("demo"); notify("demo", short(dir) + "/demo.gr")
            break
        default:
            // bare name of a script: play it
            open(path(verb + (rest ? " " + rest : "")))
            play()
            notify("playing", short(path(verb)))
        }
    }

    // ---------------------------------------------------------------- editing the script
    // Lines are 1-based in what the engine reports, and describe the saved script (the panel saves before a grid edit).
    // A pattern line: pat NAME [BAR] PATTERN [k=v ...] [# comment]. Section `si` 0 is the groundwork.
    function splitLine(raw) {
        const hash = raw.indexOf("#")
        const code = hash >= 0 ? raw.slice(0, hash) : raw
        const comment = hash >= 0 ? raw.slice(code.replace(/\s+$/, "").length) : ""
        const indent = code.match(/^\s*/)[0]
        const tok = code.trim().split(/\s+/).filter(t => t !== "")
        return { indent: indent, tok: tok, comment: comment }
    }
    // where the pattern sits in a pattern line, so an edit replaces exactly it and keeps the spacing, options and comment
    function patLine(raw) {
        const l = splitLine(raw)
        let i = 2
        if (l.tok.length > i + 1 && /^\d+$/.test(l.tok[i])) i++
        let j = i
        while (j < l.tok.length && l.tok[j].indexOf("=") < 0) j++
        let at = 0, start = -1, end = -1
        for (let k = 0; k < j; k++) {
            at = raw.indexOf(l.tok[k], at)
            if (k === i) start = at
            at += l.tok[k].length
            if (k === j - 1) end = at
        }
        return { raw: raw, start: start, end: end }
    }
    function writePat(p, pattern) {
        return p.start < 0 ? p.raw.replace(/\s*$/, " " + pattern) : p.raw.slice(0, p.start) + pattern + p.raw.slice(p.end)
    }
    // the 0-based [first, last] lines of a section's body (its header excluded); the groundwork runs to the first header
    function blockRange(lines, si) {
        const heads = sections.slice(1).map(s => s.line).sort((a, b) => a - b)
        const head = si > 0 && sections[si] ? sections[si].line : 0
        const next = heads.find(h => h > head)
        return [head, next ? next - 2 : lines.length - 1]
    }
    function findIn(lines, si, re) {
        const r = blockRange(lines, si)
        let at = -1
        for (let k = r[0]; k <= r[1] && k < lines.length; k++) if (re.test(lines[k])) at = k
        return at
    }
    // put a line into a section: after its last line matching one of `after` (tried in turn), else right after its header
    // (the groundwork: after its last line that says anything)
    function insertIn(lines, si, line, after) {
        let at = -1
        for (const re of after) { at = findIn(lines, si, re); if (at >= 0) break }
        if (at < 0) at = si > 0 ? sections[si].line - 1 : Math.max(-1, findIn(lines, si, /\S/))
        lines.splice(at + 1, 0, line)
        return lines
    }
    function lastLineOf(lines, re) {
        let at = -1
        for (let i = 0; i < lines.length; i++) if (re.test(lines[i])) at = i
        return at
    }
    function insertAfter(lines, at, line) {
        if (at >= 0) lines.splice(at + 1, 0, line)
        else if (lines.length && lines[lines.length - 1].trim() === "") lines.splice(lines.length - 1, 0, line)
        else lines.push(line)
        return lines
    }
    readonly property var patRe: /^\s*pat(tern)?\s/
    function rowRe(name) { return new RegExp("^\\s*pat(tern)?\\s+" + name.replace(/[.*+?^${}()|[\]\\]/g, "\\$&") + "\\s") }
    // the hits of one bar of one row after a click: plain toggles a hit, accent toggles an accented one
    function flipped(pattern, step, accent) {
        const c = pattern.split("")
        const ch = c[step]
        if (accent) c[step] = ch === "X" ? "x" : "X"
        else c[step] = (ch === "x" || ch === "X") ? "." : "x"
        return c.join("")
    }
    // Toggle one step of one bar of a section. A line written in this section is edited in place; a pattern the section
    // inherits gets a line of its own here (the groundwork's base → this section's base, a fill → this section's fill),
    // so changing a section never changes the others.
    function toggleCell(src, si, name, bar, step, accent) {
        const r = rowIn(si, name)
        if (!r || !r.bars[bar]) return src
        const cell = r.bars[bar]
        const pattern = flipped(cell.pattern, step, accent)
        const lines = src.split("\n")
        if (cell.line > 0 && cell.local && cell.line <= lines.length) lines[cell.line - 1] = writePat(patLine(lines[cell.line - 1]), pattern)
        else insertIn(lines, si, "pat " + name + " " + (cell.own || cell.line === 0 ? (bar + 1) + " " : "") + pattern, [rowRe(name), patRe])
        return lines.join("\n")
    }
    // give a bar a fill of its own (a copy of what plays there now), take it away again, or (an inherited fill) cancel it
    // in this section with the plain pattern
    function toggleFill(src, si, name, bar) {
        const r = rowIn(si, name)
        if (!r || !r.bars[bar]) return src
        const cell = r.bars[bar]
        const lines = src.split("\n")
        if (cell.own && cell.local) { lines.splice(cell.line - 1, 1); return lines.join("\n") }
        const pattern = cell.own ? (r.basePattern || ".".repeat(cell.pattern.length)) : cell.pattern
        return insertIn(lines, si, "pat " + name + " " + (bar + 1) + " " + pattern, [rowRe(name), patRe]).join("\n")
    }
    // mute / solo / unmute NAME ...: one line of each per section, removed once empty
    function toggleListed(src, si, word, name) {
        const lines = src.split("\n")
        const at = findIn(lines, si, new RegExp("^\\s*" + word + "\\s"))
        if (at < 0) return insertIn(lines, si, word + " " + name, [/^\s*(mute|solo|unmute)\s/, patRe, /^\s*chop\s/]).join("\n")
        const l = splitLine(lines[at])
        const names = l.tok.slice(1)
        const next = names.indexOf(name) >= 0 ? names.filter(n => n !== name) : names.concat([name])
        if (next.length === 0) lines.splice(at, 1)
        else lines[at] = l.indent + word + " " + next.join(" ") + l.comment
        return lines.join("\n")
    }
    // the M button: mute here, or (muted by the groundwork) unmute here, or undo whichever this section says
    function toggleMute(src, si, name) {
        const r = rowIn(si, name)
        if (!r) return src
        if (r.mutedHere) return toggleListed(src, si, "mute", name)
        if (r.unmutedHere) return toggleListed(src, si, "unmute", name)
        return toggleListed(src, si, r.muted && si > 0 ? "unmute" : "mute", name)
    }
    // the instrument's level, for the whole song: gain= on its groundwork fx line, or a new fx line there
    function setGain(src, name, gain) {
        const r = row(name)
        const g = String(Math.round(gain * 100) / 100)
        const lines = src.split("\n")
        if (r && r.fxLine > 0 && r.fxLine <= lines.length) {
            const l = splitLine(lines[r.fxLine - 1])
            const tok = l.tok.filter(t => !t.startsWith("gain="))
            lines[r.fxLine - 1] = l.indent + tok.join(" ") + " gain=" + g + l.comment
            return lines.join("\n")
        }
        return insertIn(lines, 0, "fx " + name + " gain=" + g, [/^\s*fx\s+(?!master\b)/, patRe, /^\s*chop\s/]).join("\n")
    }
    // bpm / steps / bars / swing of one section (the groundwork's are every section's default)
    function setBlockValue(src, si, key, value) {
        const lines = src.split("\n")
        const at = findIn(lines, si, new RegExp("^\\s*" + key + "\\s"))
        if (at >= 0) {
            const l = splitLine(lines[at])
            lines[at] = l.indent + key + " " + value + l.comment
            return lines.join("\n")
        }
        if (si > 0) lines.splice(sections[si].line, 0, key + " " + value)
        else lines.splice(Math.max(0, findIn(lines, 0, /^\s*(bpm|steps|bars|swing|seed)\s/) + 1), 0, key + " " + value)
        return lines.join("\n")
    }
    function setValue(src, key, value) { return song ? setBlockValue(src, 0, key, value) : setValueAnywhere(src, key, value) }
    function setValueAnywhere(src, key, value) {
        const re = new RegExp("^(\\s*)" + key + "\\s+\\S+.*$", "m")
        if (re.test(src)) return src.replace(re, "$1" + key + " " + value)
        return key + " " + value + "\n" + src
    }

    // ---- the order: written back as one song line (x2 for a section played twice in a row)
    function writeOrder(src, names) {
        const words = []
        for (const n of names) {
            const last = words[words.length - 1]
            if (last && last.name === n) last.times++
            else words.push({ name: n, times: 1 })
        }
        const text = words.length ? "song " + words.map(w => w.name + (w.times > 1 ? " x" + w.times : "")).join(" ") : ""
        const lines = src.split("\n")
        const at = song && song.songLines.length ? song.songLines[0] - 1 : -1
        for (const ln of (song ? song.songLines.slice(1) : []).sort((a, b) => b - a)) lines.splice(ln - 1, 1)
        if (at >= 0) { if (text) lines[at] = text; else lines.splice(at, 1) }
        else if (text) insertAfter(lines, -1, "\n" + text)
        return lines.join("\n")
    }
    function orderNames() { return order.map(o => o.name) }
    function songAppend(src, name) { return writeOrder(src, orderNames().concat([name])) }
    function songRemove(src, k) { const n = orderNames(); n.splice(k, 1); return writeOrder(src, n) }
    function songMove(src, k, by) {
        const n = orderNames()
        const j = k + by
        if (j < 0 || j >= n.length) return src
        const t = n[k]; n[k] = n[j]; n[j] = t
        return writeOrder(src, n)
    }
    // a new section at the end of the script (and of an explicit song); its name is free
    function newSectionName() {
        const taken = sections.map(s => s.name)
        let i = sections.length
        while (taken.indexOf("part" + i) >= 0) i++
        return "part" + i
    }
    function addSection(src, name) {
        let out = src.replace(/\s*$/, "") + "\n\nsection " + name + "\n"
        if (song && song.songLines.length)          // the song line sits above the new section: its number holds
            out = writeOrder(out, orderNames().concat([name]))
        return out
    }

    // ---------------------------------------------------------------- processes
    Process {
        id: lsProc
        // only looks: the folder is made when the first script is (create), never just by starting the shell
        command: root.sh("[ -d " + root.q(root.dir) + " ] && find " + root.q(root.dir) + " -maxdepth 1 -name '*.gr' | sort")
        stdout: StdioCollector {
            onStreamFinished: {
                root.files = text.split("\n").filter(l => l.trim() !== "")
                if (root.file === "" && root.files.length > 0) root.open(root.files[0])
            }
        }
    }
    Process {
        id: newProc
        property string pending: ""
        onExited: {
            root.refresh()
            root.open(newProc.pending)
        }
    }
    Process {
        id: gridProc
        property bool again: false
        stdout: StdioCollector {
            onStreamFinished: {
                try { root.song = JSON.parse(text) } catch (e) { return }
                if (gridProc.again) return                  // the script changed again meanwhile: wait for that one
                root.stale = false
                const fn = root.waiting[0]
                root.waiting = root.waiting.slice(1)
                if (fn) fn()
            }
        }
        stderr: SplitParser { onRead: line => root.say(line) }
        onExited: if (again) { again = false; root.regrid() }
    }
    Process {
        id: proc
        stdinEnabled: true
        stdout: SplitParser {
            onRead: line => {
                const m = line.match(/^bar (\d+) (\d+) (\d+) ([\d.]+) (\d+) (\S+)$/)
                if (!m) { root.say(line); return }
                const now = Date.now()
                const t = { bar: parseInt(m[1]) - 1, bars: parseInt(m[2]), at: parseFloat(m[3]), ms: parseFloat(m[4]),
                            index: parseInt(m[5]), name: m[6] }
                root.ticks = root.ticks.filter(x => x.at + x.ms > now).concat([t])
            }
        }
        stderr: SplitParser { onRead: line => root.say(line) }
        onExited: (code, status) => {
            root.running = false
            root.ticks = []
            if (code !== 0 && code !== 15) root.say("grinder exited with " + code)
        }
    }
    Process {
        id: renderProc
        property string done: ""
        stdout: SplitParser { onRead: line => root.say(line) }
        stderr: SplitParser { onRead: line => root.say(line) }
        onExited: code => root.status = code === 0 ? renderProc.done : "failed (see the log)"
    }

    FileView {
        id: reader
        printErrors: false
        watchChanges: true                 // an outside editor saved: take it in, unless the panel has unsaved typing
        onFileChanged: if (!root.dirty) reload()
        onLoaded: {
            root.text = reader.text()
            root.dirty = false
            root.regrid()
        }
        onLoadFailed: root.say("cannot read " + reader.path)
    }
    FileView { id: writer; printErrors: false }

    Component.onCompleted: refresh()
}
