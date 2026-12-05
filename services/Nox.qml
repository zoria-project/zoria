// Nox.qml — NOX, the local agent (PRESETS D40): the shell's side of bin/revish-nox. The engine is C++ (tools/apps/nox.cpp);
// it talks to the local llama-server and works in its sandbox, and tells the shell what it does, one JSON line an event.
// Here those events become what the panel (modules/panels/NoxPanel.qml) draws: the conversation, a network of the tasks,
// a tree of the files and the flow of tokens; approvals and questions wait here for a click. Desktop actions the engine
// has had approved arrive as `action` and run through Shortcuts.run, but only those DesktopMd offers.
//
// Events (stdout): hello, state, text, task, tool, file, context, request, approve, ask, action, info, error, done.
// Commands (stdin): send, approve, answer, result, stop, reset, workspace. Without the engine (not built yet, or a test),
// `qs ipc call nox inject '<line>'` feeds an event as if it had come from it.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    // ------------------------------------------------------------------ the engine
    readonly property string program: Quickshell.shellPath("bin/revish-nox")
    property bool engineThere: false
    property string model: ""
    property int nCtx: 0
    property string workspace: ""
    property string server: Config.noxServer
    property bool connected: false        // a hello came
    property bool busy: false
    property string lastError: ""
    property bool textBreak: false        // a request ended: its text is whole

    // ------------------------------------------------------------------ what it has done, for the panel
    property var messages: []      // {role: user|assistant|reasoning|info|error, text}
    property var tasks: []         // {id, title, state: todo|doing|done|dropped, deps: [id]}  ("goal" is the request)
    property var tools: []         // {id, name, args, state: running|done|error|denied, task, summary}
    property var files: []         // {path, ops: {read, ls, grep, edit, write}, added, removed, last}
    property var context: []       // {source, tokens}: what the prompt is made of, latest count per source
    property var requests: []      // {prompt_n, cache_n, predicted_n, prompt_ms, predicted_ms}
    property var approvals: []     // {id, name, args, text}: waiting for a click, the first is shown
    property var asks: []          // {id, question, options}
    property var attachments: []   // {name, path} | {name, text}: what the next request carries
    property var outputs: ({ content: 0, reasoning: 0, tools: 0 })   // characters written, for the flow's right side

    readonly property var goal: tasks.find(t => t.id === "goal") || null
    readonly property var activeTask: tasks.find(t => t.state === "doing") || null
    readonly property var totals: {
        let p = 0, c = 0, g = 0, pm = 0, gm = 0
        for (const r of requests) { p += r.prompt_n || 0; c += r.cache_n || 0; g += r.predicted_n || 0; pm += r.prompt_ms || 0; gm += r.predicted_ms || 0 }
        return { prompt: p, cache: c, predicted: g, promptMs: pm, predictedMs: gm }
    }
    readonly property int contextTokens: context.reduce((s, c) => s + (c.tokens || 0), 0)

    // ------------------------------------------------------------------ commands
    function command(obj) {
        if (!proc.running) start()
        if (proc.running) proc.write(JSON.stringify(obj) + "\n")
    }
    function start() {
        if (proc.running || !engineThere) return
        const args = [program, "--server", Config.noxServer]
        const ws = workspaceFor(attachments)
        if (ws !== "") args.push("--workspace", ws)
        if (Config.noxModel !== "") args.push("--model", Config.noxModel)
        proc.command = args
        proc.running = true
    }
    function stopEngine() { if (proc.running) proc.signal(15) }

    // the folder it works in: the setting, else the folder of the first file sent along, else its own scratch folder
    function expand(p) { return String(p).replace(/^~(?=\/|$)/, Quickshell.env("HOME") || "~") }
    function dirOf(p) { const s = expand(p); const i = s.lastIndexOf("/"); return i > 0 ? s.slice(0, i) : "/" }
    function workspaceFor(list) {
        if (Config.noxWorkspace !== "") return expand(Config.noxWorkspace)
        const f = (list || []).find(a => a.path)
        return f ? (f.isDir ? expand(f.path) : dirOf(f.path)) : ""
    }

    function send(text) {
        const t = String(text || "").trim()
        if (t === "" && attachments.length === 0) return
        // a request that brings files from another folder, with nothing going on, moves the work there
        const ws = workspaceFor(attachments)
        if (ws !== "" && workspace !== "" && ws !== workspace && !busy && Config.noxWorkspace === "") command({ cmd: "workspace", path: ws })
        messages = messages.concat([{ role: "user", text: t, attached: attachments.map(a => a.name) }])
        command({ cmd: "send", text: t, attach: attachments.map(a => a.path ? { name: a.name, path: expand(a.path) } : { name: a.name, text: a.text }),
                  desktop: DesktopMd.text() })
        attachments = []
    }
    function approve(id, answer, feedback) {
        const a = approvals.find(x => x.id === id)
        if (a) note((answer === "deny" ? "refused" : answer === "always" ? "allowed always here" : "allowed once") + " · " + describe(a))
        approvals = approvals.filter(a => a.id !== id)
        command({ cmd: "approve", id: id, answer: answer, feedback: feedback || "" })
        markTool(id, answer === "deny" ? "denied" : "running")
    }
    function answer(id, text) {
        asks = asks.filter(a => a.id !== id)
        messages = messages.concat([{ role: "user", text: text }])
        command({ cmd: "answer", id: id, text: text })
    }
    function stop() { command({ cmd: "stop" }) }
    function reset() {
        command({ cmd: "reset" })
        clearView()
    }
    function clearView() {
        messages = []; tasks = []; tools = []; files = []; context = []; requests = []; approvals = []; asks = []
        outputs = { content: 0, reasoning: 0, tools: 0 }
        lastError = ""
    }

    // ------------------------------------------------------------------ the journal: what you let it do, and what it did
    // A markdown file on this computer, one line each (PRESETS D40: every action waits for a click and goes into a journal).
    readonly property string journalPath: (Quickshell.env("XDG_STATE_HOME") || ((Quickshell.env("HOME") || "") + "/.local/state"))
                                          + "/revish/nox/journal.md"
    function note(text) {
        const line = "- " + Qt.formatDateTime(new Date(), "yyyy-MM-dd HH:mm:ss") + " · " + String(text).replace(/\s*\n\s*/g, " ")
                     + (workspace !== "" ? " · in " + workspace.replace(Quickshell.env("HOME") || "\u0000", "~") : "")
        Quickshell.execDetached(["sh", "-c", 'mkdir -p "$(dirname "$1")" && { [ -s "$1" ] || printf "# NOX: what you let it do\\n\\n" > "$1"; } && printf "%s\\n" "$2" >> "$1"',
                                 "sh", journalPath, line])
    }
    function openJournal() {
        Quickshell.execDetached(["sh", "-c", 'mkdir -p "$(dirname "$1")" && { [ -s "$1" ] || printf "# NOX: what you let it do\\n\\n" > "$1"; } && exec xdg-open "$1"',
                                 "sh", journalPath])
    }

    // ------------------------------------------------------------------ things sent to it from the desktop
    function attachPath(path, isDir) {
        const p = String(path)
        const name = p.replace(/\/+$/, "").split("/").pop() || p
        attachments = attachments.filter(a => a.path !== p).concat([{ name: name, path: p, isDir: !!isDir }])
        Panels.setOpen("nox", true)
    }
    function attachText(name, text) {
        const t = String(text || "")
        if (t.trim() === "") return
        attachments = attachments.filter(a => a.name !== name).concat([{ name: name, text: t }])
        Panels.setOpen("nox", true)
    }
    function detach(name) { attachments = attachments.filter(a => a.name !== name) }
    // a right click's quick verbs (PRESETS D40): "ask" leaves it waiting as a chip for your words; "summarise" and "rename"
    // ask at once. A rename is only suggested; the file is renamed by a command that waits for your click like any other.
    function verb(what, path, isDir) {
        attachPath(path, isDir)
        const name = String(path).replace(/\/+$/, "").split("/").pop()
        if (what === "summarise")
            send(isDir ? "Summarise what is in the folder " + name + ": what it is for, and what is in it, briefly."
                       : "Summarise " + name + " for me: what it is, and what is in it, briefly.")
        else if (what === "rename")
            send("Read " + name + " and suggest a clearer file name for it, from what is in it (keep its extension). "
                 + "Ask me first; rename it in its folder only after I agree.")
    }
    // the selection (the primary one) or the clipboard, by a key (Shortcuts: nox:selection, nox:clipboard)
    function attachPaste(which) {
        paste.which = which
        paste.command = which === "selection" ? ["wl-paste", "--primary", "--no-newline", "--type", "text"] : ["wl-paste", "--no-newline", "--type", "text"]
        paste.running = true
    }

    // ------------------------------------------------------------------ events
    function handle(line) {
        let e
        try { e = JSON.parse(line) } catch (err) { return false }
        if (!e || typeof e !== "object" || !e.ev) return false
        switch (e.ev) {
        case "hello":
            model = e.model || ""; nCtx = e.n_ctx || 0; workspace = e.workspace || ""; server = e.server || Config.noxServer
            connected = e.ok !== false
            if (e.ok === false) lastError = "no answer from " + server      // the engine runs, its server does not (an error follows)
            break
        case "state": busy = !!e.busy; break
        case "text": {
            const kind = e.kind === "reasoning" ? "reasoning" : "assistant"
            const d = String(e.delta || "")
            const last = messages.length ? messages[messages.length - 1] : null
            if (last && last.role === kind && !textBreak) {
                const m = messages.slice(); m[m.length - 1] = Object.assign({}, last, { text: last.text + d }); messages = m
            } else messages = messages.concat([{ role: kind, text: d }])
            textBreak = false
            const o = Object.assign({}, outputs); o[kind === "reasoning" ? "reasoning" : "content"] += d.length; outputs = o
            break
        }
        case "task": {
            const t = { id: String(e.id), title: String(e.title || e.id), state: e.state || "todo", deps: (e.deps || []).map(String) }
            const i = tasks.findIndex(x => x.id === t.id)
            const l = tasks.slice()
            if (i >= 0) l[i] = t; else l.push(t)
            tasks = l
            break
        }
        case "tool": {
            const t = { id: String(e.id), name: e.name || "", args: e.args || {}, state: e.state || "running", task: e.task ? String(e.task) : "", summary: e.summary || "" }
            const i = tools.findIndex(x => x.id === t.id)
            const l = tools.slice()
            if (i >= 0) l[i] = Object.assign({}, l[i], t); else l.push(t)
            tools = l
            if (i < 0) { const o = Object.assign({}, outputs); o.tools += JSON.stringify(t.args).length; outputs = o }
            break
        }
        case "file": {
            const p = String(e.path || "")
            if (p === "") break
            const op = e.op || "read"
            const i = files.findIndex(x => x.path === p)
            const l = files.slice()
            const f = i >= 0 ? Object.assign({}, l[i]) : { path: p, ops: {}, added: 0, removed: 0, last: "" }
            f.ops = Object.assign({}, f.ops); f.ops[op] = (f.ops[op] || 0) + 1
            f.added += e.added || 0; f.removed += e.removed || 0; f.last = op; f.tool = e.tool || ""
            if (i >= 0) l[i] = f; else l.push(f)
            files = l
            break
        }
        case "context": {
            const s = String(e.source || "?")
            const l = context.filter(c => c.source !== s)
            l.push({ source: s, tokens: e.tokens || 0 })
            context = l
            break
        }
        case "request":
            textBreak = true                    // what the next request writes is a new message, not more of this one
            requests = requests.concat([{ prompt_n: e.prompt_n || 0, cache_n: e.cache_n || 0, predicted_n: e.predicted_n || 0,
                                          prompt_ms: e.prompt_ms || 0, predicted_ms: e.predicted_ms || 0 }])
            break
        case "approve":
            approvals = approvals.filter(a => a.id !== String(e.id)).concat([{ id: String(e.id), name: e.name || "", args: e.args || {}, text: e.text || "" }])
            markTool(String(e.id), "waiting")
            break
        case "ask":
            asks = asks.filter(a => a.id !== String(e.id)).concat([{ id: String(e.id), question: e.question || "?", options: e.options || [] }])
            break
        case "action": runAction(String(e.id), String(e.action || "")); break
        case "info": messages = messages.concat([{ role: "info", text: String(e.text || "") }]); break
        case "error":
            lastError = String(e.text || "")
            messages = messages.concat([{ role: "error", text: lastError }])
            break
        case "done": busy = false; break
        default: return false
        }
        return true
    }
    // what the approval bar says it wants: "run make test", "edit src/a.c", "do on the desktop: go to workspace 2"
    function describe(a) {
        if (!a) return ""
        const args = a.args || {}
        if (a.name === "desktop") return "do on the desktop: " + DesktopMd.label(a.text || args.action || "")
        if (a.name === "bash") return "run " + (args.cmd || a.text || "")
        if (a.name === "edit" || a.name === "write") return a.name + " " + (args.path || a.text || "")
        return a.name + (a.text ? ": " + a.text : "")
    }
    function markTool(id, state) {
        const i = tools.findIndex(x => x.id === id)
        if (i < 0) return
        const l = tools.slice(); l[i] = Object.assign({}, l[i], { state: state }); tools = l
    }
    // an approved desktop action: only what DesktopMd offers, never a shell command
    function runAction(id, action) {
        if (!DesktopMd.allows(action)) {
            command({ cmd: "result", id: id, ok: false, text: "not an action this desktop offers: " + action })
            return
        }
        DesktopMd.run(action)
        note("did on the desktop · " + DesktopMd.label(action) + " (" + action + ")")
        messages = messages.concat([{ role: "info", text: "desktop: " + DesktopMd.label(action) }])
        command({ cmd: "result", id: id, ok: true, text: "done: " + action })
    }

    // ------------------------------------------------------------------ processes
    Process {
        id: proc
        stdinEnabled: true
        stdout: SplitParser { onRead: line => root.handle(line) }
        stderr: SplitParser { onRead: line => { if (String(line).trim() !== "") console.info("nox: " + line) } }
        onRunningChanged: if (!running) { root.connected = false; root.busy = false }
        onExited: (code, status) => {
            if (code !== 0 && code !== 15) {
                root.lastError = "the engine stopped (" + code + ")"
                root.messages = root.messages.concat([{ role: "error", text: root.lastError }])
            }
        }
    }
    Process {
        id: probe
        command: ["sh", "-c", "[ -x \"$1\" ]", "sh", root.program]
        onExited: code => root.engineThere = code === 0
    }
    Process {
        id: paste
        property string which: "clipboard"
        stdout: StdioCollector { onStreamFinished: root.attachText(paste.which, text) }
    }
    Component.onCompleted: probe.running = true
    // the engine appears once built (scripts/build-apps.sh): look again when the panel opens
    Connections {
        target: Panels
        function onOpenChanged() { if (Panels.isOpen("nox") && !root.engineThere) probe.running = true }
    }
}
