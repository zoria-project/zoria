// Nox.qml — NOX, the local agent, from the shell's side. NOX is a program of its own since 2026-12-22 (~/Projects/nox, built
// here as bin/zoria-nox, `app.sh nox`): its window, its engine, its settings and its models are there. The shell hands it
// things from the desktop (a question from the launcher, a file, a window's program, a day of STRATA) and answers what it
// asks about the desktop (IPC "nox" in shell.qml: desktop, act, label, mount; services/DesktopMd.qml decides what is allowed).
// What it is doing now the shell reads from the small file it keeps (now.json): never a word of the conversation.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string program: Quickshell.shellPath("bin/zoria-nox")
    property bool engineThere: false           // the program is built
    readonly property string stateDir: (Quickshell.env("XDG_STATE_HOME") || ((Quickshell.env("HOME") || "") + "/.local/state")) + "/zoria/nox"

    // ------------------------------------------------------------------ what it is doing (now.json, written by the program)
    property var now: ({})
    readonly property bool connected: now.connected === true
    readonly property bool busy: now.busy === true
    readonly property bool serving: now.serving === true          // a model it started is up, or coming up
    readonly property string starting: now.starting || ""
    readonly property string mode: now.mode || Config.noxMode
    readonly property string model: now.model || ""
    readonly property string workspace: now.workspace || Config.noxWorkspace
    readonly property string destination: now.to || "local"
    // its settings, as it has them; before its first start, what this shell's settings said (it takes them over then)
    readonly property string server: now.server || Config.noxServer
    readonly property string modelFile: now.modelFile !== undefined ? now.modelFile : Config.noxModelFile
    readonly property string modelDirs: now.modelDirs !== undefined ? now.modelDirs : Config.noxModelDirs
    function look() { nowFile.reload() }       // the program says when it wrote (IPC nox changed)
    FileView {
        id: nowFile
        path: root.stateDir + "/now.json"
        printErrors: false
        onLoaded: {
            let o = {}
            try { o = JSON.parse(text()) || {} } catch (e) { return }
            root.now = o
            if (o.pid > 0) { alive.pid = o.pid; alive.running = true }
        }
    }
    Process {                                  // a file left by one that crashed says nothing about now
        id: alive
        property int pid: 0
        command: ["sh", "-c", '[ "$(cat "/proc/$1/comm" 2>/dev/null)" = zoria-nox ]', "sh", String(pid)]
        onExited: code => { if (code !== 0 && root.now.pid === pid) root.now = Object.assign({}, root.now, { pid: 0, connected: false, busy: false, serving: false, starting: "" }) }
    }

    // ------------------------------------------------------------------ handing things over
    // {attach: [{path} | {name, text}], send: words, set: {mode, workspace, serverArgs, modelFile}, do: "stop" | "reset" |
    // "stopModel", start: a model's file}. The program comes up, or the one that runs takes it. It goes in on its standard
    // input through a file only you can read, gone at once: never a command line, which others could see. NOX is not the
    // shell's child: it stays when the shell reloads.
    function hand(o) {
        if (!engineThere) { probe.running = true; Panels.run("nox", ["--show"]); return }          // app.sh says what is missing
        carrier.createObject(root, { load: JSON.stringify(o) })
    }
    Component {
        id: carrier
        Process {
            property string load: ""
            command: ["sh", "-c", 'umask 077; f=$(mktemp "${XDG_RUNTIME_DIR:-/tmp}/zoria-nox-XXXXXX") || exit 1; cat >"$f"; '
                                  + 'setsid -f sh "$1" nox --take <"$f" >/dev/null 2>&1; rm -f "$f"', "sh", Quickshell.shellPath("scripts/app.sh")]
            stdinEnabled: true
            running: true
            onStarted: { write(load); stdinEnabled = false }
            onExited: destroy()
        }
    }
    function send(text) { hand({ send: String(text) }) }
    function attachPath(path) { hand({ attach: [{ path: String(path) }] }) }
    function attachText(name, text) { if (String(text || "").trim() !== "") hand({ attach: [{ name: String(name), text: String(text) }] }) }
    function setMode(m) { hand({ set: { mode: String(m) } }) }
    function useServer(url) { hand({ set: { server: String(url) } }) }        // a model that runs already (ADMIN, AI)
    function setWorkspace(path) { hand({ set: { workspace: String(path) } }) }
    function stop() { if (busy) hand({ "do": "stop" }) }
    function reset() { if (now.pid > 0) hand({ "do": "reset" }) }
    function startModel(path) { hand({ start: String(path) }) }
    function stopModel() { if (serving) hand({ "do": "stopModel" }) }

    // a right click's quick verbs (PRESETS D40): "ask" leaves it waiting as a chip for your words; "summarise" and "rename"
    // ask at once. A rename is only suggested; the file is renamed by a command that waits for your click like any other.
    function verb(what, path, isDir) {
        const name = String(path).replace(/\/+$/, "").split("/").pop()
        const words = what === "summarise"
            ? (isDir ? "Summarise what is in the folder " + name + ": what it is for, and what is in it, briefly."
                     : "Summarise " + name + " for me: what it is, and what is in it, briefly.")
            : what === "rename"
            ? "Read " + name + " and suggest a clearer file name for it, from what is in it (keep its extension). "
              + "Ask me first; rename it in its folder only after I agree." : ""
        hand(words === "" ? { attach: [{ path: String(path) }] } : { attach: [{ path: String(path) }], send: words })
    }
    // the selection (the primary one) or the clipboard, by a key (Shortcuts: nox:selection, nox:clipboard)
    function attachPaste(which) {
        paste.which = which
        paste.command = which === "selection" ? ["wl-paste", "--primary", "--no-newline", "--type", "text"] : ["wl-paste", "--no-newline", "--type", "text"]
        paste.running = true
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
        hand({ send: String(text) })
        return true
    }
    // STRATA: the day as the journal kept it (the applications in front, what played, the notes saved) and your own entry
    function summariseDay(day) {
        if (refused("strata")) return false
        const d = String(day || Journal.today)
        if (!/^\d{4}-\d{2}-\d{2}$/.test(d)) return false
        hand({ attach: [{ path: Journal.stateDir + "/" + d + ".json" }, { path: Journal.entryDir + "/" + d + ".md" }],
               send: "These are my day journal's record of " + d + " (times are seconds since midnight) and what I wrote about that day. "
                     + "Summarise the day in a few lines: what I worked on and for how long, when the breaks were, anything that stands out. No advice unless I ask." })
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
                root.hand({ attach: [{ name: "program " + about.name, text: (about.extra !== "" ? about.extra + "\n\n" : "") + text }],
                            send: "This is what the system says about the program " + about.name + " . What is it doing, and does anything look unusual? Be brief." })
            }
        }
    }
    // SYSADMIN: what a view shows now (a table's rows or a text), with a question about it
    function aboutView(title, body) {
        if (refused("sysadmin") || String(body || "").trim() === "") return false
        hand({ attach: [{ name: "sysadmin: " + title, text: String(body).slice(0, 24000) }],
               send: "This is what SYSADMIN's \"" + title + "\" view shows now. What stands out, and is there anything I should look at or fix? Be brief; suggest commands, do not run them unless I ask." })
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

    // ------------------------------------------------------------------ the journal: what you let it do, and what it did
    // A markdown file on this computer, one line each; NOX writes it, and SYSADMIN's models add what they did for it.
    readonly property string journalPath: stateDir + "/journal.md"
    function note(text) {
        const line = "- " + Qt.formatDateTime(new Date(), "yyyy-MM-dd HH:mm:ss") + " · " + String(text).replace(/\s*\n\s*/g, " ")
        Quickshell.execDetached(["sh", "-c", 'mkdir -p "$(dirname "$1")" && { [ -s "$1" ] || printf "# NOX: what you let it do\\n\\n" > "$1"; } && printf "%s\\n" "$2" >> "$1"',
                                 "sh", journalPath, line])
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
}
