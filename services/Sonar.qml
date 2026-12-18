// Sonar.qml — who your programs talk to, what listens, what the firewall says (the SONAR panel, PRESETS D31), and the
// notice when a program reaches a host it never reached before.
// While the panel is open the helper (bin/revish-helper sonar watch, tools/helper/sonar.cpp) reads every two seconds:
// each program's hosts with the round trip, the traffic and how long it has known them; the sockets that wait for
// others to connect and whether the firewall lets anyone in; ufw's state and rules (its files are readable by anyone).
// With the panel closed a quick look every 20 s (sonar check) only finds new program → host pairs, for the notice
// (Config.sonarNewHosts; browsers and the like stay quiet unless asked, "Not for …" silences one more).
// Blocking a host is ufw's, as root: SONAR stages it and Apply runs the commands the helper prints through pkexec, one
// password question per rule. Nothing runs as root otherwise.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string helper: Quickshell.shellPath("bin/revish-helper")
    readonly property bool active: Panels.isOpen("net")
    property var hosts: []
    property var listen: []
    property var firewall: ({ tool: "", present: false, active: false, incoming: "unknown", outgoing: "unknown", rules: [], blocked: [] })
    property var quiet: []
    property bool ready: false

    property string selected: ""            // "program|address"
    property string program: ""             // the program the browser (the inspector look) has open
    readonly property var selectedHost: hosts.find(h => key(h) === selected) || null
    function key(h) { return h.prog + "|" + h.ip }
    function label(h) { return h ? (h.host || h.ip) : "" }
    function select(h) { if (h) { selected = key(h); program = h.prog } }

    // SONAR as an application (ROADMAP Open work 7.4): the readings, the notice of new hosts and the firewall's commands
    // stay in the shell, which reads while the panel is open wherever it is; the application shows the readings
    // (services/HostedMirror.qml) and sends what is clicked. The host it looks at goes both ways (a notice's "Show").
    HostedMirror {
        id: mirror
        key: "net"
        state: ({ hosts: root.hosts, listen: root.listen, firewall: root.firewall, quiet: root.quiet, ready: root.ready,
                  selected: root.selected, program: root.program, staged: root.staged, applying: root.applying, applyNote: root.applyNote })
        onReceived: s => {
            root.hosts = s.hosts || []; root.listen = s.listen || []; if (s.firewall) root.firewall = s.firewall
            root.quiet = s.quiet || []; root.ready = !!s.ready
            root.staged = s.staged || []; root.applying = !!s.applying; root.applyNote = s.applyNote || ""
            if (!mirror.quiet()) { root.selected = s.selected || ""; root.program = s.program || "" }
        }
    }
    function sendView() { mirror.forward("view", [selected, program], true) }
    onSelectedChanged: if (mirror.inApp && mirror.synced && !mirror.applying) Qt.callLater(sendView)
    onProgramChanged: if (mirror.inApp && mirror.synced && !mirror.applying) Qt.callLater(sendView)
    function fromApp(fn, a) {
        switch (fn) {
        case "view": selected = String(a[0] || ""); program = String(a[1] || ""); break
        case "stage": stage(String(a[0]), a[1], !!a[2]); break
        case "unstage": unstage(String(a[0])); break
        case "revert": revert(); break
        case "apply": apply(); break
        default: return false
        }
        return true
    }
    // the programs on the map: how many hosts, their traffic, whether one of them is new
    readonly property var programs: {
        const by = {}
        for (const h of hosts) {
            const p = by[h.prog] || (by[h.prog] = { prog: h.prog, hosts: 0, conns: 0, rateIn: 0, rateOut: 0, fresh: false, system: h.system })
            p.hosts++; p.conns += h.conns; p.rateIn += h.rateIn; p.rateOut += h.rateOut; p.fresh = p.fresh || h.new
        }
        return Object.values(by).sort((a, b) => a.prog.toLowerCase().localeCompare(b.prog.toLowerCase()))
    }
    function hostsOf(prog) { return hosts.filter(h => h.prog === prog) }

    // ------------------------------------------------------------------------------------------------ the firewall
    property var staged: []                 // [{ ip, label, undo }]: what Apply will do
    property bool applying: false
    property string applyNote: ""
    property var queue: []
    function isBlocked(ip) { return (firewall.blocked || []).indexOf(ip) >= 0 }
    function isStaged(ip) { return staged.some(s => s.ip === ip) }
    function stage(ip, text, undo) { if (mirror.forward("stage", [ip, text || "", !!undo])) return; if (!isStaged(ip)) { staged = staged.concat([{ ip: ip, label: text || ip, undo: !!undo }]); applyNote = "" } }
    function unstage(ip) { if (mirror.forward("unstage", [ip])) return; staged = staged.filter(s => s.ip !== ip) }
    function revert() { if (mirror.forward("revert")) return; staged = []; applyNote = "" }
    // one rule per host and direction, each through pkexec (the system asks for the password); stops at a refusal
    readonly property int questions: staged.length * (firewall.incoming === "allow" ? 2 : 1)
    function apply() {
        if (mirror.forward("apply")) return
        if (applying || staged.length === 0) return
        applying = true
        applyNote = ""
        queue = []
        plan.pending = [["block", staged.filter(s => !s.undo).map(s => s.ip)], ["unblock", staged.filter(s => s.undo).map(s => s.ip)]].filter(p => p[1].length > 0)
        plan.next()
    }
    Process {
        id: plan
        property var pending: []
        function next() {
            if (pending.length === 0) { runner.next(); return }
            const p = pending[0]
            pending = pending.slice(1)
            command = [root.helper, "sonar", p[0]].concat(p[1])
            running = true
        }
        stdout: StdioCollector {
            onStreamFinished: {
                try { root.queue = root.queue.concat(JSON.parse(text)) } catch (e) { root.applyNote = "Could not plan the rules."; root.applying = false; return }
                plan.next()
            }
        }
    }
    Process {
        id: runner
        function next() {
            if (root.queue.length === 0) {
                root.applying = false
                if (root.applyNote === "") { root.applyNote = "Applied."; root.staged = [] }
                return
            }
            command = ["pkexec"].concat(root.queue[0])
            root.queue = root.queue.slice(1)
            running = true
        }
        onExited: code => {
            if (code !== 0) {
                root.queue = []
                root.applying = false
                root.applyNote = code === 126 || code === 127 ? "Not applied: the password question was dismissed or refused." : "Not applied: ufw said no (" + code + ")."
                return
            }
            next()
        }
    }

    // ------------------------------------------------------------------------------------------------ reading
    function parse(line) {
        let d
        try { d = JSON.parse(line) } catch (e) { return }
        root.hosts = d.hosts || []
        root.listen = d.listen || []
        if (d.firewall) root.firewall = d.firewall
        root.quiet = d.quiet || []
        root.ready = true
        if (root.selected !== "" && !root.selectedHost) root.selected = ""
        if (root.program !== "" && !root.hosts.some(h => h.prog === root.program)) root.program = ""
        if (d.fresh && d.fresh.length > 0) root.tell(d.fresh)
    }
    onActiveChanged: if (!active) ready = false
    Process {
        id: watch
        running: root.active && !mirror.inApp && !Debug.off("sonar")
        command: [root.helper, "sonar", "watch", "2"]
        stdout: SplitParser { onRead: line => root.parse(line) }
    }
    Timer {                                 // with the panel closed: only the new hosts, for the notice
        interval: 20000
        repeat: true
        running: Config.sonarNewHosts && !root.active && !mirror.inApp && !Debug.off("sonar")
        onTriggered: if (!check.running) check.running = true
    }
    // one reading while the panel is closed (ZORIAFS: sonar/ctl refresh), so that sonar/hosts and listen are not empty
    function refresh() { if (!mirror.inApp && !root.active && !once.running) once.running = true }
    Process {
        id: once
        command: [root.helper, "sonar", "once"]
        stdout: StdioCollector { onStreamFinished: root.parse(text.trim()) }
    }
    Process {
        id: check
        command: [root.helper, "sonar", "check"]
        stdout: StdioCollector { onStreamFinished: { try { const f = JSON.parse(text).fresh; if (f && f.length) root.tell(f) } catch (e) {} } }
    }

    // ------------------------------------------------------------------------------------------------ the notice
    // At most one notice a minute, and nothing about a program told about in the last ten; the rest wait in the map.
    property var told: ({})                 // program -> when
    property real lastNotice: 0
    function tell(fresh) {
        if (!Config.sonarNewHosts) return
        const t = Date.now()
        const news = fresh.filter(f => !(told[f.prog] > t - 600000))
        if (news.length === 0 || t - lastNotice < 60000) return
        const progs = news.map(f => f.prog).filter((p, i, a) => a.indexOf(p) === i)
        const next = Object.assign({}, told)
        for (const p of progs) next[p] = t
        told = next
        lastNotice = t
        const lines = news.slice(0, 3).map(f => f.prog + " → " + (f.host ? f.host + " (" + f.ip + ")" : f.ip) + " :" + f.ports[0] + (f.service ? " " + f.service : ""))
        if (news.length > 3) lines.push("and " + (news.length - 3) + " more")
        const args = ["notify-send", "-a", "FATHOM", "-i", "network-wireless", "-A", "show=Show in FATHOM"]
        if (progs.length === 1) args.push("-A", "quiet=Not for " + progs[0])
        args.push("-A", "mute=Mute FATHOM")
        noticeComponent.createObject(root, { command: args.concat([Theme.say("NEW HOST"), lines.join("\n")]), first: news[0], prog: progs.length === 1 ? progs[0] : "" })
    }
    Component {
        id: noticeComponent
        Process {
            id: notice
            property var first: null
            property string prog: ""
            running: true
            stdout: StdioCollector {
                onStreamFinished: {
                    const a = text.trim()
                    if (a === "show") { Panels.setOpen("net", true); root.selected = notice.first.prog + "|" + notice.first.ip; root.program = notice.first.prog }
                    else if (a === "mute") Settings.setConfig("sonarNewHosts", false)
                    else if (a === "quiet" && notice.prog !== "") Quickshell.execDetached([root.helper, "sonar", "quiet", notice.prog])
                }
            }
            onExited: Qt.callLater(() => notice.destroy())
        }
    }

    // ------------------------------------------------------------------------------------------------ figures
    function rate(b) { return NetMon.rate(b || 0) }
    function ago(epoch) {
        if (!epoch) return "before FATHOM"
        const s = Math.max(0, Date.now() / 1000 - epoch)
        return s < 60 ? "just now" : s < 3600 ? Math.round(s / 60) + " min ago" : s < 86400 ? Math.round(s / 3600) + " h ago" : Math.round(s / 86400) + " d ago"
    }
    readonly property var verdictWords: ({ open: "reachable", limited: "some sources only", denied: "blocked by the firewall", local: "this computer only", unguarded: "reachable, no firewall" })
}
