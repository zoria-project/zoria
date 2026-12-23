// Jobs.qml — background commands started from the launcher (">" mode), and the builds and virtual machines that run
// without it (a cargo or makepkg an agent started, WinBoat): `> jobs` lists both. The outside ones are looked for only
// while that view is open (`zoria-helper jobs`, tools/helper/jobs.cpp), can be watched, never stopped, and tell nobody.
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
    property int selectedId: 0     // the one whose output is shown; 0 or one that is gone = the newest
    readonly property var current: all.find(j => j.id === selectedId) || (all.length > 0 ? all[0] : null)
    readonly property int runningCount: jobs.filter(j => j.running).length

    property int rev: 0            // bump = output changed (job objects are mutated in place)
    signal changed()
    signal finished(var job)       // one started here ended by itself (services/Cables.qml)
    signal buildEnded(real secs)   // one that runs outside the shell did, while somebody listens; how long it ran

    // ------------------------------------------------------------------ what runs outside the shell
    property bool watching: false  // the launcher's jobs view is open
    property bool hearing: false   // a cable waits for a build to end: a slow look, also with the view closed
    property bool wondered: false  // the desktop rabbit would like to know of the long ones: a look a minute
    property bool awaited: false   // it sits by a kettle: how the build goes, every four seconds
    property var builds: []        // { key, name, started, folder }: those that ran at the last look, while somebody listens
    property var heard: ({})       // the builds that ran at the last look: key -> their age, in seconds
    onHearingChanged: if (!wondered) heard = ({})
    onWonderedChanged: if (!hearing) heard = ({})
    function listen(answer) {
        const now = ({})
        for (const f of answer.jobs || []) if (f.kind === "build") now[f.pid + ":" + f.start] = f.age || 1
        const over = hearing || wondered ? Object.keys(heard).filter(k => !now[k]) : []
        if (over.length) buildEnded(Math.max(...over.map(k => heard[k])))
        heard = now
        const next = !(hearing || wondered) ? [] : (answer.jobs || []).filter(f => f.kind === "build").map(f => ({ key: f.pid + ":" + f.start,
            name: String(f.name || "build"), started: Date.now() - (f.age || 1) * 1000, folder: String(f.cwd || "") }))
        if (next.map(b => b.key).join() !== builds.map(b => b.key).join()) builds = next
    }
    property var outside: []       // { id, outside: true, key, pid, kind, label, project, cwd, disk, cores, mem, cpu, lines, hasTail, running, started, ended }
    readonly property var all: jobs.concat(outside).sort((a, b) => b.id - a.id)
    readonly property int runningAll: all.filter(j => j.running).length
    property var seen: ({})        // key -> { ticks, now }: what the processor's share is worked out from
    onWatchingChanged: if (!watching) { outside = outside.filter(j => j.running); seen = ({}) }

    function step(by) {
        const i = all.indexOf(current)
        if (i >= 0) selectedId = all[Math.max(0, Math.min(all.length - 1, i + by))].id
    }
    function take(answer) {
        const found = answer.jobs || [], next = [], ticks = ({})
        const shown = current && current.outside ? current.pid : 0
        for (const f of found) {
            const key = f.pid + ":" + f.start
            const old = outside.find(j => j.key === key)
            const before = seen[key]
            const cpu = before && answer.now > before.now ? Math.max(0, (f.ticks - before.ticks) / f.clk / (answer.now - before.now)) : -1
            ticks[key] = { ticks: f.ticks, now: answer.now }
            next.push({ id: old ? old.id : nextId++, outside: true, key: key, pid: f.pid, kind: f.kind, cmd: f.name, label: f.name, project: f.project,
                        cwd: f.cwd, disk: f.disk, cores: f.cores, mem: f.mem, cpu: cpu, running: true, code: 0, ended: 0,
                        started: old ? old.started : Date.now() - f.age * 1000,
                        hasTail: f.pid === shown ? answer.hasTail : old ? old.hasTail : false,
                        lines: f.pid === shown ? String(answer.tail).split("\n") : old ? old.lines : [] })
        }
        // one that ended stays, with what it said last, for as long as you look
        for (const j of outside)
            if (!next.some(n => n.key === j.key)) next.push(j.running ? Object.assign({}, j, { running: false, ended: Date.now() }) : j)
        seen = ticks
        const had = current ? current.id : 0
        outside = next
        // what you look at stays, also when something newer starts beside it
        const stay = all.some(j => j.id === had) ? had : current ? current.id : 0
        if (stay !== 0 && selectedId !== stay) selectedId = stay
        rev++
    }
    Process {
        id: look
        stdout: StdioCollector { onStreamFinished: { try { const a = JSON.parse(text); root.listen(a); if (root.watching) root.take(a) } catch (e) {} } }
    }
    Timer { id: poll; interval: 1500; running: root.watching; repeat: true; triggeredOnStart: true; onTriggered: root.lookNow() }
    Timer { interval: root.hearing || root.awaited ? 4000 : 60000; running: (root.hearing || root.wondered) && !root.watching; repeat: true; triggeredOnStart: true; onTriggered: root.lookNow() }
    onSelectedIdChanged: if (watching && current && current.outside) lookNow()
    function lookNow() {
        if (look.running) return
        const own = Object.keys(processes).map(k => Number(processes[k].processId)).filter(p => p > 0)
        look.command = [Quickshell.shellPath("bin/zoria-helper"), "jobs"]
            .concat(current && current.outside && current.running ? [String(current.pid)] : [], own.length ? ["--skip", own.join(",")] : [])
        look.running = true
    }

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
                if (!job || !job.running) { p.destroy(); return }      // stopped by you: it is over already, and no failure
                root.end(job, code)
                root.finished(job)
                if (!Ui.launcher) {
                    const last = job.lines.length > 0 ? job.lines[job.lines.length - 1] : ""
                    Quickshell.execDetached(["notify-send", "-a", "ZORIA", "-i", code === 0 ? "dialog-information" : "dialog-error",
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
        selectedId = job.id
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

    // It is over. The list gets a new object: one changed in place is the same value to whoever shows it, and the jobs view
    // went on saying "running", with a button to stop it.
    function end(job, code) {
        job.running = false
        job.code = code
        job.ended = Date.now()
        jobs = jobs.map(j => j === job ? Object.assign({}, job) : j)
        touch()
    }
    function kill(job) {
        if (!job || job.outside || !job.running) return
        const proc = processes[String(job.id)]
        if (!proc) return
        const pid = Number(proc.processId)
        job.lines.push("^C  stopping process group" + (pid > 0 ? " " + pid : ""))
        // Stop tracking immediately as a terminal would after ^C. Setting
        // running=false also terminates Quickshell's QProcess wrapper; the
        // helper escalates against the whole setsid process group.
        end(job, 130)
        if (pid > 0) Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/job-kill.sh"), String(pid)])
        proc.running = false
    }
    function clearFinished() { jobs = jobs.filter(j => j.running); changed() }
}
