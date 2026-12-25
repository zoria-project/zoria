// Sched.qml — systemd timers + crontab (bin/zoria-helper sched), actions and a user-timer wizard. Without systemd (OpenRC)
// there are no timers: yours are lines of your crontab, written here (cron.js).
// System units need root: those actions go through pkexec (the panel steps aside for the dialog).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config
import "cron.js" as Cron

Singleton {
    id: root

    property var system: []
    property var user: []
    property var cron: []
    property bool cronOnly: false     // no systemd: what repeats is cron's
    property bool hasCron: true
    property bool loading: false
    property string output: ""        // last action output / logs
    property string outputTitle: ""
    property string preview: ""       // systemd-analyze calendar result for the wizard
    readonly property string userDir: Quickshell.env("HOME") + "/.config/systemd/user"

    function q(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'" }
    function ctl(t) { return t.scope === "user" ? "systemctl --user " : "pkexec systemctl " }

    function reload() {
        if (listProc.running) return
        loading = true
        listProc.running = true
    }

    function sh(title, cmd, then) {
        const p = procComp.createObject(root, { title: title, then: then || null })
        if (/\bpkexec\b/.test(cmd)) Ui.watchAuth(60)
        p.command = ["sh", "-c", cmd + " 2>&1"]
        p.running = true
    }

    function runNow(t) { sh("start " + t.service, ctl(t) + "start --no-block " + q(t.service) + " && echo started " + q(t.service), () => later.restart()) }
    function setEnabled(t, on) {
        sh((on ? "enable " : "disable ") + t.timer, ctl(t) + (on ? "enable --now " : "disable --now ") + q(t.timer), () => reload())
    }
    function logs(t) {
        sh("journal // " + t.service, "journalctl " + (t.scope === "user" ? "--user " : "") + "-u " + q(t.service) + " -n 80 --no-pager -o short-iso")
    }
    function edit(t) {
        const inner = t.scope === "user" ? "systemctl --user edit --full " + q(t.timer) : "sudo systemctl edit --full " + q(t.timer)
        Quickshell.execDetached([Config.terminal, "-e", "sh", "-c", inner])
    }
    function removeUserTimer(t) {
        if (!t.ours) return
        const base = t.timer.replace(/\.timer$/, "")
        sh("remove " + t.timer, "systemctl --user disable --now " + q(t.timer) + "; rm -f " + q(userDir + "/" + base + ".timer") + " " + q(userDir + "/" + base + ".service")
           + " && systemctl --user daemon-reload && echo removed " + q(t.timer), () => reload())
    }

    // schedule: calendar expression ("daily", "Mon *-*-* 09:00") or "every 15min" (monotonic)
    function timerSection(schedule) {
        schedule = String(schedule).trim().replace(/\s+/g, " ")          // one line: a second would be a directive of its own
        const m = schedule.match(/^every\s+(.+)$/i)
        return m ? "OnBootSec=" + m[1] + "\nOnUnitActiveSec=" + m[1] : "OnCalendar=" + schedule + "\nPersistent=true"
    }
    function checkSchedule(schedule) {
        const s = String(schedule).trim()
        if (s === "") { preview = ""; return }
        if (cronOnly) {
            const c = Cron.cron(s)
            preview = c ? "in your crontab: " + c : "cron cannot say that. Try: daily, Mon..Fri 09:00, *-*-* 18:30, every 15min, or cron's own five fields"
            return
        }
        const m = s.match(/^every\s+(.+)$/i)
        const cmd = m ? "systemd-analyze timespan " + q(m[1]) : "systemd-analyze calendar --iterations=3 " + q(s)
        const p = procComp.createObject(root, { title: "", then: out => { root.preview = out.trim() }, quiet: true })
        p.command = ["sh", "-c", cmd + " 2>&1"]
        p.running = true
    }
    function createUserTimer(name, command, schedule, desc) {
        name = String(name).trim()
        if (!/^[A-Za-z0-9_.-]+$/.test(name)) { output = "name: letters, digits, . _ - only"; outputTitle = "new timer"; return false }
        if (String(command).trim() === "" || String(schedule).trim() === "") { output = "command and schedule are required"; outputTitle = "new timer"; return false }
        if (cronOnly) return addCron(name, desc, schedule, command)
        // systemd unit syntax: quote for ExecStart, double % and $
        const exec = String(command).trim().replace(/[\r\n]+/g, "; ").replace(/\\/g, "\\\\").replace(/"/g, '\\"').replace(/%/g, "%%").replace(/\$/g, "$$$$")
        const d = String(desc || command).replace(/[\r\n]+/g, " ").replace(/%/g, "%%")
        const service = "[Unit]\nDescription=" + d + "\n\n[Service]\nType=oneshot\nExecStart=/bin/sh -c \"" + exec + "\"\n"
        const timer = "[Unit]\nDescription=" + d + " (timer)\n\n[Timer]\n" + timerSection(schedule) + "\n\n[Install]\nWantedBy=timers.target\n"
        const p = procComp.createObject(root, { title: "create " + name + ".timer", then: () => reload() })
        p.command = ["sh", "-c",
            "[ -e \"$1/$2.timer\" ] && { echo \"$2.timer already exists\"; exit 1; }; "
            + "mkdir -p \"$1\" && printf '%s' \"$3\" > \"$1/$2.service\" && printf '%s' \"$4\" > \"$1/$2.timer\" "
            + "&& systemctl --user daemon-reload && systemctl --user enable --now \"$2.timer\" 2>&1 && echo \"created $1/$2.timer\" && systemctl --user list-timers \"$2.timer\" --no-pager",
            "sh", userDir, name, service, timer]
        p.running = true
        return true
    }

    // ---- your crontab, where it is the one that repeats things (scripts/crontab.sh)
    function crontab(title, args) {
        const p = procComp.createObject(root, { title: title, then: () => reload() })
        p.command = ["sh", Quickshell.shellPath("scripts/crontab.sh")].concat(args)
        p.running = true
    }
    function addCron(name, desc, schedule, command) {
        if (Cron.cron(schedule) === "") { output = "cron cannot say \"" + schedule + "\""; outputTitle = "new timer"; return false }
        crontab("create " + name, ["add", name, Cron.line(name, desc || "", schedule, command)])
        return hasCron
    }
    function removeCron(c) { crontab("remove // " + c.cmd, ["remove", c.line]) }
    function runCron(c) { sh("run // " + c.cmd, c.cmd.replace(/\\%/g, "%"), null) }
    function editCron() { Quickshell.execDetached([Config.terminal, "-e", "crontab", "-e"]) }

    Timer { id: later; interval: 1500; onTriggered: root.reload() }

    Process {
        id: listProc
        command: [Quickshell.shellPath("bin/zoria-helper"), "sched"]
        stdout: StdioCollector {
            onStreamFinished: {
                root.loading = false
                try {
                    const d = JSON.parse(text)
                    root.cronOnly = d.init !== "systemd"; root.hasCron = d.crontab !== false
                    root.system = d.system; root.user = d.user; root.cron = d.cron
                } catch (e) { root.output = "could not read timers"; root.outputTitle = "error" }
            }
        }
    }
    Component {
        id: procComp
        Process {
            id: p
            property string title
            property var then
            property bool quiet: false
            stdout: StdioCollector {
                onStreamFinished: {
                    if (!p.quiet) { root.outputTitle = p.title; root.output = text.trim() || "(no output)" }
                    if (p.then) p.then(text)
                    p.destroy()
                }
            }
        }
    }
    Timer {
        interval: 30000
        repeat: true
        running: Panels.isOpen("sched")
        triggeredOnStart: true
        onTriggered: root.reload()
    }
}
