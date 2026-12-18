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
    property var queued: []                    // commands given while the engine was ending: they go to the next one
    function command(obj) {
        if (engineEnding) { queued = queued.concat([obj]); return }
        if (!proc.running) start()
        if (proc.running) proc.write(JSON.stringify(obj) + "\n")
    }
    function start() {
        if (proc.running || !engineThere) return
        const args = [program, "--server", Config.noxServer]
        const ws = workspaceFor(attachments)
        if (ws !== "") args.push("--workspace", ws)
        if (Config.noxModel !== "") args.push("--model", Config.noxModel)
        if (Config.noxInZoriafs && ZoriaFs.mounted) args.push("--zoriafs", ZoriaFs.mountDir)
        if (external) args.push("--external")
        args.push("--mode", Config.noxMode, "--write", Config.noxWrite, "--exec", Config.noxExec, "--outside", Config.noxOutside)
        proc.command = args
        proc.running = true
    }
    property bool engineEnding: false          // asked to stop, not gone yet: nothing is written to it meanwhile
    function stopEngine() { if (proc.running) { engineEnding = true; proc.signal(15) } }

    // ------------------------------------------------------------------ local models only (PRESETS D45)
    // NOX sends nothing to a model that is not on this machine or your own network. Using one that is elsewhere is an
    // override made on purpose: three screens in a row in the panel, each with its own button, cancelled by any of them.
    // It is no setting (nothing but those three clicks turns it on) and it is taken back with one.
    property bool external: false              // the override is on
    property int overrideStep: 0               // 0: no question open; 1..3: which of the three screens shows
    property string destination: "local"       // where requests go, as the engine says: "local" or the provider's host
    property bool blocked: false               // the address is not local and the override is off: nothing is sent
    function beginOverride() { if (!external) overrideStep = 1 }
    function confirmOverride(step) {
        if (step !== overrideStep || step < 1) return                     // each screen answers only for itself, in order
        if (step < 3) { overrideStep = step + 1; return }
        overrideStep = 0
        external = true
        externalFile.setText(JSON.stringify({ external: true, since: new Date().toISOString() }) + "\n")
        note("external inference allowed (the three confirmations) · " + Config.noxServer)
        stopEngine()
    }
    function cancelOverride() { overrideStep = 0 }
    function backToLocal() {
        overrideStep = 0
        if (!external) return
        external = false
        externalFile.setText(JSON.stringify({ external: false }) + "\n")
        note("back to local models only")
        stopEngine()
    }
    function providerKey() { if (destination !== "local") Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/nox-key.sh"), destination]) }
    FileView {
        id: externalFile
        path: Quickshell.statePath("nox-external.json")
        printErrors: false
        onLoaded: { try { root.external = JSON.parse(text()).external === true } catch (e) {} }
    }

    // ------------------------------------------------------------------ where else it is offered (ROADMAP 25)
    // Each place has its own switch in Settings → NOX. Off, the place shows nothing of NOX and what it would have sent
    // is refused here as well (a menu entry left open, a script, a key): nothing reaches a model from there.
    readonly property var places: ({ launcher: "noxInLauncher", files: "noxInFiles", strata: "noxInStrata", sonar: "noxInSonar", sysadmin: "noxInSysadmin", zoriafs: "noxInZoriafs" })
    function offered(place) { return engineThere && Config[places[place]] === true }
    function refused(place) {
        if (Config[places[place]] === true) return false
        console.info("nox: " + place + " is switched off in the settings; nothing was sent")
        return true
    }
    // the launcher's "?": a question or a task handed over on purpose
    function ask(text) {
        if (refused("launcher") || String(text || "").trim() === "") return false
        Panels.setOpen("nox", true)
        send(text)
        return true
    }
    // STRATA: the day as the journal kept it (the applications in front, what played, the notes saved) and your own entry
    function summariseDay(day) {
        if (refused("strata")) return false
        const d = String(day || Journal.today)
        if (!/^\d{4}-\d{2}-\d{2}$/.test(d)) return false
        attachPath(Journal.stateDir + "/" + d + ".json", false)
        attachPath(Journal.entryDir + "/" + d + ".md", false)
        send("These are my day journal's record of " + d + " (times are seconds since midnight) and what I wrote about that day. "
             + "Summarise the day in a few lines: what I worked on and for how long, when the breaks were, anything that stands out. No advice unless I ask.")
        return true
    }
    // SONAR and the scanner: what a program is doing, from what the system says of it (read here, never by the model)
    function aboutProgram(pid, name, extra) {
        if (refused("sonar") || (!(pid > 0) && String(name || "") === "")) return false
        about.pid = pid > 0 ? pid : 0; about.name = String(name || pid); about.extra = String(extra || "")
        // a window whose process is not known yet is found by its program's name (the newest one of that name)
        about.command = ["sh", "-c", 'p=$1; [ "$p" -gt 0 ] 2>/dev/null || p=$(pgrep -n -x -- "$2" || pgrep -n -f -- "$2"); [ -n "$p" ] || { echo "no such process: $2"; exit 0; }; echo "## process"; ps -o pid,ppid,user,etime,pcpu,pmem,rss,nlwp,args -p "$p" 2>&1; '
            + 'echo; echo "## its children"; ps -o pid,pcpu,pmem,args --ppid "$p" 2>/dev/null | head -20; '
            + 'echo; echo "## sockets"; ss -tunpH 2>/dev/null | grep -F "pid=$p," | head -40; '
            + 'echo; echo "## open files (count)"; ls "/proc/$p/fd" 2>/dev/null | wc -l', "sh", String(about.pid), about.name]
        about.running = true
        return true
    }
    Process {
        id: about
        property int pid: 0
        property string name: ""
        property string extra: ""
        stdout: StdioCollector {
            onStreamFinished: {
                root.attachText("program " + about.name, (about.extra !== "" ? about.extra + "\n\n" : "") + text)
                root.send("This is what the system says about the program " + about.name + " . What is it doing, and does anything look unusual? Be brief.")
            }
        }
    }
    // SYSADMIN: what a view shows now (a table's rows or a text), with a question about it
    function aboutView(title, body) {
        if (refused("sysadmin") || String(body || "").trim() === "") return false
        attachText("sysadmin: " + title, String(body).slice(0, 24000))
        send("This is what SYSADMIN's \"" + title + "\" view shows now. What stands out, and is there anything I should look at or fix? Be brief; suggest commands, do not run them unless I ask.")
        return true
    }
    function aboutWindow() {                       // the focused window's program (a key: nox:window)
        const w = Windows.nativeWindows.find(x => x.activated)
        return aboutProgramOf(w)
    }
    function aboutProgramOf(w) {
        if (!w) return false
        const hit = Scan.windows ? Scan.windows.find(x => x.id === w || x.title === w.title) : null
        return aboutProgram(hit && hit.pid > 0 ? hit.pid : 0, w.appId || w.title, "window: " + (w.appId || "?") + " — " + (w.title || ""))
    }

    // ------------------------------------------------------------------ what it is for, what it may do (ROADMAP 25)
    property string mode: Config.noxMode
    property var policy: ({ write: Config.noxWrite, exec: Config.noxExec, outside: Config.noxOutside })      // as the engine holds it
    property var grants: []                    // folders outside its own it was let into: {path, write}
    function set(key, value) { const item = Settings.schema.find(i => i.key === key); if (item) Settings.set(item, value) }
    function setMode(m) {
        if (busy || m === Config.noxMode) return
        set("noxMode", m)
        clearView()                             // another job is a new conversation
    }
    function cycle(key) {                       // a click on a permission in the panel: ask → allow → never → ask
        const order = ["ask", "allow", "never"]
        set(key, order[(order.indexOf(Config[key]) + 1) % 3])
    }
    function revoke(path) { command({ cmd: "revoke", path: path }) }
    function setWorkspace(path) {
        const p = String(path || "").trim()
        set("noxWorkspace", p)
        if (p !== "" && proc.running && !busy) { command({ cmd: "workspace", path: expand(p) }); clearView() }
    }
    function pickWorkspace() { picker.running = true }
    Connections {
        target: Config
        function onNoxModeChanged() { if (proc.running) root.command({ cmd: "mode", name: Config.noxMode }) }
        function onNoxWriteChanged() { if (proc.running) root.command({ cmd: "policy", write: Config.noxWrite }) }
        function onNoxExecChanged() { if (proc.running) root.command({ cmd: "policy", exec: Config.noxExec }) }
        function onNoxOutsideChanged() { if (proc.running) root.command({ cmd: "policy", outside: Config.noxOutside }) }
        function onNoxInZoriafsChanged() { if (proc.running) root.command({ cmd: "zoriafs", path: Config.noxInZoriafs && ZoriaFs.mounted ? ZoriaFs.mountDir : "" }) }
        // another server (Settings, the panel's USE, NOX starting Ollama): the engine meets it afresh, never mid-answer
        function onNoxServerChanged() { if (proc.running && !root.busy) root.stopEngine(); root.findModels() }
    }
    Connections {
        target: ZoriaFs
        function onMountedChanged() { if (proc.running) root.command({ cmd: "zoriafs", path: Config.noxInZoriafs && ZoriaFs.mounted ? ZoriaFs.mountDir : "" }) }
    }

    // ------------------------------------------------------------------ its model: what answers, what is on disk, starting one
    property var servers: []                   // llama-servers that answer here: {url, model, n_ctx}
    property var modelFiles: []                // GGUF files found: {path, name, size}
    property string llamaServer: ""            // the llama-server program, "" when it is not installed
    property string ollamaProgram: ""          // the ollama program, "" when it is not installed
    // Ollama's own address (OLLAMA_HOST, else its default); when NOX is set to it and nothing answers, NOX may start
    // `ollama serve` itself, and then stops it again when done (ROADMAP 198). Ollama run as a service is never stopped.
    readonly property string ollamaUrl: {
        let h = String(Quickshell.env("OLLAMA_HOST") || "127.0.0.1:11434").replace(/^https?:\/\//, "").replace(/\/$/, "")
        if (h.startsWith(":")) h = "127.0.0.1" + h
        if (!/:\d+$/.test(h)) h += ":11434"
        return "http://" + h.replace(/^0\.0\.0\.0:/, "127.0.0.1:")
    }
    readonly property bool onOllama: String(Config.noxServer).replace(/\/$/, "") === ollamaUrl
    readonly property bool ollamaServing: ollama.running
    property bool looking: false
    property string starting: ""               // the file being started (its name), "" when none is
    readonly property bool serving: llama.running || ollama.running
    function findModels() {
        if (finder.running || !engineThere) return
        looking = true
        finder.running = true
    }
    function port() { const m = String(Config.noxServer).match(/:(\d+)\/?$/); return m ? m[1] : "8080" }
    // Start llama-server for a file, at the address in the settings; it is the shell's child and ends with it.
    function startModel(path) {
        if (llama.running || llamaServer === "" || servers.some(s => s.url === String(Config.noxServer).replace(/\/$/, ""))) return false
        idleStopped = ""
        set("noxModelFile", path)
        starting = String(path).split("/").pop()
        lastError = ""
        llama.command = [llamaServer, "-m", path, "--host", "127.0.0.1", "--port", port()].concat(String(Config.noxServerArgs).split(/\s+/).filter(s => s !== ""))
        llama.running = true
        waitModel.tries = 0
        waitModel.restart()
        note("started the model " + starting)
        return true
    }
    function stopModel() {
        idleStopped = ""
        if (llama.running) { llama.signal(15); note("stopped the model") }
        if (ollama.running) { ollama.signal(15); note("stopped Ollama") }
    }
    // Start `ollama serve` at Ollama's address and point NOX at it; only when it is installed and nothing answers there
    function startOllama(evenIfListed) {
        if (ollama.running || llama.running || ollamaProgram === "" || starting !== "" || (!evenIfListed && servers.some(s => s.url === ollamaUrl))) return false
        idleStopped = ""
        if (!onOllama) set("noxServer", ollamaUrl)
        starting = "Ollama"
        lastError = ""
        // one that already runs (a service: the usual way) is only used, never a second started nor that one stopped
        ollama.command = ["sh", "-c", '"$1" ps >/dev/null 2>&1 && exit 0; exec "$1" serve', "sh", ollamaProgram]
        ollama.environment = { OLLAMA_HOST: ollamaUrl.replace(/^http:\/\//, "") }
        ollama.running = true
        waitModel.tries = 0
        waitModel.restart()
        note("started Ollama")
        return true
    }
    function useServer(url) {
        set("noxServer", url)
        stopEngine()
        findModels()
    }
    Process {
        id: finder
        command: [root.program, "--models", "--server", Config.noxServer]
        environment: ({ REVISH_NOX_MORE_DIRS: Models.folders })
        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    const o = JSON.parse(text)
                    root.servers = o.servers || []
                    root.modelFiles = (o.files || []).sort((a, b) => a.name.localeCompare(b.name))
                    root.llamaServer = o.llama_server || ""
                    root.ollamaProgram = o.ollama || ""
                } catch (e) {}
                root.looking = false
                const here = String(Config.noxServer).replace(/\/$/, "")
                if (root.starting !== "" && root.servers.some(s => s.url === here)) {      // the model is up: the engine meets it afresh
                    root.starting = ""
                    waitModel.stop()
                    if (root.resuming) {                     // back after idling: the same conversation goes on
                        if (root.connected || !proc.running) root.flushPending()
                        else { root.flushAfterExit = true; root.stopEngine() }   // the engine never met a model: it meets this one afresh
                        return
                    }
                    root.stopEngine()
                    root.messages = root.messages.concat([{ role: "info", text: "the model is up" }])
                }
            }
        }
        onExited: root.looking = false
    }
    Timer {
        id: waitModel
        property int tries: 0
        interval: 1500; repeat: true
        onTriggered: {
            if ((!llama.running && !ollama.running) || ++tries > 120) {
                stop()
                if (root.starting !== "") { root.lastError = "the model did not come up"; root.starting = "" }
                root.pendingSend = null; root.resuming = false
                return
            }
            root.findModels()
        }
    }
    Process {
        id: ollama
        onExited: (code, status) => {
            if (root.starting !== "" && code === 0) {          // it was running already: not NOX's to stop, the request goes now
                root.starting = ""
                waitModel.stop()
                root.flushPending()
            } else if (root.starting !== "") { root.lastError = "ollama stopped (" + code + ")"; root.starting = ""; root.pendingSend = null; root.resuming = false }
            root.findModels()
        }
    }
    Process {
        id: llama
        onExited: (code, status) => {
            if (root.starting !== "") { root.lastError = "llama-server stopped (" + code + ")"; root.starting = ""; root.pendingSend = null; root.resuming = false }
            root.findModels()
        }
    }
    Process {                                   // a folder for it to work in, asked for with the desktop's own dialog
        id: picker
        command: ["sh", "-c", 'if command -v kdialog >/dev/null 2>&1; then kdialog --title "A folder for NOX" --getexistingdirectory "${1:-$HOME}"; '
                              + 'elif command -v zenity >/dev/null 2>&1; then zenity --file-selection --directory --title="A folder for NOX" --filename="${1:-$HOME}/"; fi',
                  "sh", root.workspace]
        stdout: StdioCollector { onStreamFinished: { const p = text.trim(); if (p !== "") root.setWorkspace(p) } }
    }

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
        if (starting === "" && onOllama && ollamaProgram !== "" && !ollama.running && !llama.running) {
            // NOX is on Ollama: the request waits while `ollama ps` asks whether it runs (a list of servers can be old);
            // it goes at once if it does, else NOX starts Ollama and the request waits for it
            idleStopped = ""
            if (startOllama(true)) {
                resuming = true
                messages = messages.concat([{ role: "user", text: t, attached: attachments.map(a => a.name) }])
                pendingSend = sendCommand(t)
                attachments = []
                return
            }
        }
        if (idleStopped !== "" && idleStopped !== "ollama" && starting === "" && !llama.running && llamaServer !== "") {
            // NOX let the model go while idle: it comes back for this request, which waits for it (the conversation stays)
            const file = idleStopped
            idleStopped = ""
            if (startModel(file)) {
                resuming = true
                messages = messages.concat([{ role: "user", text: t, attached: attachments.map(a => a.name) }])
                pendingSend = sendCommand(t)
                attachments = []
                return
            }
        }
        if (Config.noxAutoStart && Config.noxModelFile !== "" && !connected && starting === "" && !llama.running && servers.length === 0 && llamaServer !== "")
            startModel(Config.noxModelFile)             // the answer comes once it is up: send again then
        // a request that brings files from another folder, with nothing going on, moves the work there
        const ws = workspaceFor(attachments)
        if (ws !== "" && workspace !== "" && ws !== workspace && !busy && Config.noxWorkspace === "") command({ cmd: "workspace", path: ws })
        messages = messages.concat([{ role: "user", text: t, attached: attachments.map(a => a.name) }])
        command(sendCommand(t))
        attachments = []
    }
    function sendCommand(t) {
        return { cmd: "send", text: t, attach: attachments.map(a => a.path ? { name: a.name, path: expand(a.path) } : { name: a.name, text: a.text }),
                 desktop: DesktopMd.text() }
    }

    // ------------------------------------------------------------------ done with, the models leave memory (ROADMAP 198)
    // After the last answer and Config.noxUnloadAfter idle minutes: a llama-server NOX started is stopped (only that frees
    // a plain server's memory) and starts again with the next request, which waits for it; a server NOX did not start is
    // asked to let its models go where it can (router-mode llama-server, Ollama: `revish-nox --unload`), and loads them
    // again by itself when asked. A server elsewhere is never touched.
    property bool used: false                  // a request went to a model since it was last let go
    property string idleStopped: ""            // the file stopped for idling: the next request starts it again
    property bool resuming: false              // that start is under way: the engine keeps its conversation
    property var pendingSend: null             // the request waiting for it
    property bool flushAfterExit: false        // send it once the engine has ended and starts again
    onBusyChanged: { if (busy) { used = true; idle.stop() } else armIdle() }
    function armIdle() { if (used && Config.noxUnloadAfter > 0) idle.restart(); else idle.stop() }
    function letGo() {
        if (busy || approvals.length > 0 || asks.length > 0 || starting !== "") { armIdle(); return }
        used = false
        const after = Config.noxUnloadAfter + (Config.noxUnloadAfter === 1 ? " idle minute" : " idle minutes")
        if (ollama.running) {                      // NOX started Ollama: stopping it takes its models with it
            idleStopped = "ollama"
            servers = servers.filter(x => x.url !== ollamaUrl)
            ollama.signal(15)
            note("stopped Ollama after " + after)
            messages = messages.concat([{ role: "info", text: "Ollama and its models left memory after " + after + "; the next request starts it again" }])
        } else if (llama.running) {
            idleStopped = Config.noxModelFile
            const here = String(Config.noxServer).replace(/\/$/, "")
            servers = servers.filter(x => x.url !== here)        // gone now, not when the next look says so
            llama.signal(15)
            note("let the model go after " + after)
            messages = messages.concat([{ role: "info", text: "the model left memory after " + after + "; the next request starts it again" }])
        } else if (!external && engineThere) {
            unloader.after = after
            unloader.running = true
        }
    }
    Timer {
        id: idle
        // a test may count in seconds (REVISH_TEST and REVISH_NOX_IDLE_MS); otherwise minutes
        interval: Quickshell.env("REVISH_TEST") === "1" && Quickshell.env("REVISH_NOX_IDLE_MS") ? Number(Quickshell.env("REVISH_NOX_IDLE_MS"))
                  : Math.max(1, Config.noxUnloadAfter) * 60000
        onTriggered: root.letGo()
    }
    Connections {
        target: Config
        function onNoxUnloadAfterChanged() { root.armIdle() }
    }
    Process {
        id: unloader
        property string after: ""
        command: [root.program, "--unload", "--server", Config.noxServer]
        stdout: StdioCollector {
            onStreamFinished: {
                let gone = []
                try { gone = JSON.parse(text).unloaded || [] } catch (e) {}
                if (gone.length === 0) return
                root.note("let " + gone.join(", ") + " go after " + unloader.after)
                root.messages = root.messages.concat([{ role: "info", text: gone.join(", ") + " left memory after " + unloader.after }])
            }
        }
    }
    function flushPending() {
        if (engineEnding) { flushAfterExit = true; return }       // it goes to the engine that starts next
        const p = pendingSend
        pendingSend = null
        resuming = false
        if (p) command(p)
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
            mode = e.mode || Config.noxMode
            policy = { write: e.write || Config.noxWrite, exec: e.exec || Config.noxExec, outside: e.outside || Config.noxOutside }
            grants = e.grants || []
            destination = e.to || "local"
            blocked = e.blocked === true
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
        if (a.name === "zoria") return "zoriafs: " + (a.text || ((args.op || "write") + " /zoria/" + (args.path || "")))
        if (a.name === "bash") return "run " + (args.cmd || a.text || "")
        if (a.name === "edit" || a.name === "write") return a.name + " " + (args.path || a.text || "")
        if (a.name === "outside") return (args.write ? "change " : "read ") + (args.path || "") + ", outside its folder (always: all of " + (args.folder || "") + ")"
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
        // the desktop agent reads the desktop again after each thing it did, once the windows have settled
        if (mode === "desktop") { settle.id = id; settle.action = action; settle.restart() }
        else command({ cmd: "result", id: id, ok: true, text: "done: " + action })
    }
    Timer {
        id: settle
        property string id: ""
        property string action: ""
        interval: 600
        onTriggered: root.command({ cmd: "result", id: id, ok: true, text: "done: " + action + "\n\n[desktop.md]\n" + DesktopMd.text().trim() + "\n[/desktop.md]" })
    }

    // ------------------------------------------------------------------ processes
    Process {
        id: proc
        stdinEnabled: true
        stdout: SplitParser { onRead: line => root.handle(line) }
        stderr: SplitParser { onRead: line => { if (String(line).trim() !== "") console.info("nox: " + line) } }
        onRunningChanged: if (!running) {
            root.connected = false; root.busy = false; root.engineEnding = false
            if (root.flushAfterExit) { root.flushAfterExit = false; Qt.callLater(root.flushPending) }
            if (root.queued.length > 0) {
                const q = root.queued
                root.queued = []
                Qt.callLater(() => { for (const c of q) root.command(c) })
            }
        }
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
        onExited: code => { root.engineThere = code === 0; if (root.engineThere && Panels.isOpen("nox")) root.findModels() }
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
        function onOpenChanged() {
            if (!Panels.isOpen("nox")) return
            if (!root.engineThere) probe.running = true
            else root.findModels()
        }
    }
}
