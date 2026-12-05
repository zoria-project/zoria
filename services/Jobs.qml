// Jobs.qml — background commands started from the launcher (">" mode).
// Output is captured (last 400 lines per job); when a job finishes while the
// launcher is closed a notification reports the exit code and last line.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root

    property var jobs: []          // newest first: { id, cmd, label, lines, code, running, started, ended }
    property var processes: ({})   // job id -> Process; never stored inside the job value
    property int nextId: 1
    readonly property int maxLines: 400
    readonly property var current: jobs.length > 0 ? jobs[0] : null
    readonly property int runningCount: jobs.filter(j => j.running).length

    property int rev: 0            // bump = output changed (job objects are mutated in place)
    signal changed()

    function touch() { rev++; jobs = jobs.slice(); changed() }
    function byId(id) { return jobs.find(j => j.id === id) || null }

    // ------------------------------------------------------------------ privilege escalation
    // Background commands have no tty, so sudo/doas cannot ask for a password there.
    //   sudo ...  -> sudo -A with ksshaskpass (KDE password dialog), otherwise pkexec
    //   doas ...  -> pkexec (doas has no askpass mechanism)
    readonly property string userShell: String(Quickshell.env("SHELL") || "/bin/sh")
    property var tools: []
    Process {
        running: true
        command: ["sh", "-c", "for t in ksshaskpass pkexec sudo doas; do command -v \"$t\"; done"]
        stdout: StdioCollector { onStreamFinished: root.tools = text.split("\n").filter(s => s !== "") }
    }
    function tool(name) { return tools.find(t => t.endsWith("/" + name)) || "" }
    readonly property var privRe: /^\s*(sudo|doas)(\s+|$)(.*)$/
    function needsPrivilege(cmd) { return privRe.test(cmd) }
    // commands that need a real terminal (prompts, full-screen TUIs, shells)
    readonly property var interactiveRe: /^\s*(-i|-s|su|passwd|ssh|htop|btop|top|vi|vim|nvim|nano|less|more|man|tmux|screen|paru|yay|pacman|mc|ranger|nmtui|fdisk|cfdisk|parted|mysql|psql|python3?|bash|zsh|fish|sh)(\s|$)/
    function interactive(cmd) {
        const m = String(cmd).match(privRe)
        const rest = m ? m[3] : String(cmd)
        return (!!m && rest.trim() === "") || interactiveRe.test(rest)
    }
    function elevate(cmd) {
        const m = String(cmd).match(privRe)
        if (!m) return cmd
        const rest = m[3]
        const askpass = tool("ksshaskpass")
        if (m[1] === "sudo" && askpass !== "") return "env SUDO_ASKPASS=" + askpass + " sudo -A " + rest
        if (tool("pkexec") !== "" && !/^\s*-/.test(rest)) return "pkexec " + rest
        return cmd
    }

    Component {
        id: procComp
        Process {
            id: p
            property int jobId: -1
            function add(data) {
                const job = root.byId(p.jobId)
                if (!job) return
                job.lines.push(String(data))
                if (job.lines.length > root.maxLines) job.lines.splice(0, job.lines.length - root.maxLines)
                p.flush.restart()
            }
            stdout: SplitParser { onRead: data => p.add(data) }
            stderr: SplitParser { onRead: data => p.add(data) }
            onExited: (code, status) => {
                const job = root.byId(p.jobId)
                delete root.processes[String(p.jobId)]
                if (!job) { p.destroy(); return }
                job.running = false
                job.code = code
                job.ended = Date.now()
                root.touch()
                if (!Ui.launcher) {
                    const last = job.lines.length > 0 ? job.lines[job.lines.length - 1] : ""
                    Quickshell.execDetached(["notify-send", "-a", "ReviSH", "-i", code === 0 ? "dialog-information" : "dialog-error",
                        "JOB #" + job.id + (code === 0 ? " done" : " failed (exit " + code + ")"),
                        "$ " + job.cmd + (last !== "" ? "\n" + last : "")])
                }
                p.destroy()
            }
            // many lines per second: repaint at most every 80 ms
            property Timer flush: Timer { interval: 80; onTriggered: root.touch() }
        }
    }

    // run "cmd" in the background; label is what the palette called it.
    // userShell = typed by you -> runs in $SHELL (fish syntax works); otherwise POSIX sh
    function run(cmd, label, inUserShell) {
        if (!cmd || cmd.trim() === "") return null
        const job = { id: nextId++, cmd: cmd, label: label || "", lines: [], code: -1, running: true, started: Date.now(), ended: 0 }
        jobs = [job].concat(jobs.filter(j => j.running).concat(jobs.filter(j => !j.running)).slice(0, 19))
        const p = procComp.createObject(root, { jobId: job.id })
        processes[String(job.id)] = p
        const wrapped = elevate(cmd)
        if (/\bpkexec\b|SUDO_ASKPASS|\bsudo\s+-A\b/.test(wrapped)) Ui.watchAuth(90)
        // Give every job its own process group. Ctrl+C can then interrupt the
        // command and all of its descendants, not merely the wrapper shell.
        p.command = ["setsid", inUserShell ? userShell : "sh", "-c", wrapped]
        p.running = true
        changed()
        return job
    }

    function kill(job) {
        if (!job || !job.running) return
        const proc = processes[String(job.id)]
        if (!proc) return
        const pid = Number(proc.processId)
        job.lines.push("^C  stopping process group" + (pid > 0 ? " " + pid : ""))
        // Stop tracking immediately as a terminal would after ^C. Setting
        // running=false also terminates Quickshell's QProcess wrapper; the
        // helper escalates against the whole setsid process group.
        job.running = false
        job.code = 130
        job.ended = Date.now()
        touch()
        if (pid > 0) Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/job-kill.sh"), String(pid)])
        proc.running = false
    }
    function clearFinished() { jobs = jobs.filter(j => j.running); changed() }
}
