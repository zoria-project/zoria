// Admin.qml — engine behind the YaST-style admin panel.
//
// Categories live in services/admin/Cat*.qml. A category either has a single
// pane or several "views" (tabs). A pane is: query (shell command) -> parser ->
// table rows (or raw text), plus row actions and global actions.
// EVERY command is written to the terminal pane ("$ ..."): queries with exit
// code and line count, actions with their full output. Root actions use pkexec.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config
import qs.services.admin

Singleton {
    id: root

    // handles for category files (they must not import qs.services themselves)
    readonly property var sysmon: SysMon
    readonly property var sleepLock: SleepLock
    readonly property var config: Config

    // ------------------------------------------------------------------ terminal
    readonly property ListModel lines: ListModel {}
    readonly property int maxLines: 2000
    readonly property string user: Quickshell.env("USER") || ""

    function write(kind, text) {
        const t = Qt.formatTime(new Date(), "HH:mm:ss")
        const parts = String(text).split("\n")
        if (parts.length > 1 && parts[parts.length - 1] === "") parts.pop()
        for (let i = 0; i < parts.length; i++) lines.append({ t: t, k: kind, s: parts[i] })
        const over = lines.count - maxLines
        if (over > 0) lines.remove(0, over)
    }
    function clearLog() { lines.clear() }

    // ------------------------------------------------------------------ runner
    Component {
        id: runnerComp
        Process {
            id: p
            property var callback: null
            property bool quiet: false
            property bool echo: true
            property string buffer: ""
            property int count: 0
            stdout: SplitParser {
                onRead: data => {
                    p.buffer += data + "\n"
                    p.count++
                    if (!p.quiet && p.echo) root.write("out", data)
                }
            }
            onExited: (code, status) => {
                if (!p.quiet) root.write(code === 0 ? "ok" : "err", "[exit " + code + (p.echo ? "" : ", " + p.count + " lines") + "]")
                if (p.callback) p.callback(p.buffer, code)
                p.destroy()
            }
        }
    }

    // run("cmd", { quiet, action, echo, done: (out, code) => {} })
    function run(cmd, opts) {
        const o = opts || {}
        const echo = o.echo !== undefined ? o.echo : true
        if (!o.quiet) write(o.action ? "act" : "cmd", "$ " + cmd)
        if (/\bpkexec\b|SUDO_ASKPASS|\bsudo\s+-A\b/.test(cmd)) Ui.watchAuth(90)
        const p = runnerComp.createObject(root, { quiet: !!o.quiet, echo: echo, callback: o.done || null })
        p.command = ["sh", "-c", "exec </dev/null; " + cmd + " 2>&1"]
        p.running = true
    }

    // ------------------------------------------------------------------ the LOG shell
    // GUI actions run visibly in the panel's LOG shell (your $SHELL in tmux) when it exists:
    // sudo asks for the password right there, pkexec becomes sudo, TUIs just work.
    function ttyCmd(cmd) { return String(cmd).replace(/(^|[;&|(]\s*|\s)pkexec\s+/g, "$1sudo ") }

    // interactive command (pacman, passwd, container shell)
    function runInTerminal(cmd) {
        if (AdminTerm.available) {
            write("act", "$ " + cmd + "   (log shell)")
            AdminTerm.switchTo("log")
            AdminTerm.run("log", ttyCmd(cmd))
            return
        }
        write("act", "$ " + cmd + "   (" + Config.terminal + ")")
        Quickshell.execDetached(termWords().concat(["-e", "sh", "-c", cmd + "; echo; printf '[ENTER] close'; read _"]))
    }

    // ------------------------------------------------------------------ helpers for category files
    function termWords() { return String(Config.terminal || "xterm").trim().split(/\s+/) }       // "foot --server" is a program and its option
    function q(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'" }
    function sudo(cmd, owner) { return (owner && owner === user) ? cmd : "pkexec " + cmd }
    function scopeFlag() { return opt.scope === "user" ? " --user" : "" }
    function systemctl(args) { return (opt.scope === "user" ? "systemctl --user " : "pkexec systemctl ") + args }
    function stripAnsi(s) { return s.replace(/\x1b\[[0-9;?]*[A-Za-z]/g, "") }
    function has(tool) { return tools.indexOf(tool) >= 0 }
    function script(name) { return q(Quickshell.shellPath("scripts/" + name)) }
    function helper(part) { return q(Quickshell.shellPath("bin/zoria-helper")) + " " + part }      // tools/helper
    function launch(cmd) { return "setsid -f " + cmd + " >/dev/null 2>&1; echo started: " + q(cmd) }

    // container engine: explicit choice, otherwise podman, otherwise docker
    function engine() {
        if (opt.engine && has(opt.engine)) return opt.engine
        return has("podman") ? "podman" : (has("docker") ? "docker" : "podman")
    }

    // nmcli -t: ":" separator, escaped as "\:"
    function splitNm(line) {
        const out = []
        let cur = ""
        for (let i = 0; i < line.length; i++) {
            const c = line[i]
            if (c === "\\" && i + 1 < line.length) { cur += line[++i]; continue }
            if (c === ":") { out.push(cur); cur = ""; continue }
            cur += c
        }
        out.push(cur)
        return out
    }
    // "a|b|c" lines -> rows; keys name the data fields
    function pipeRows(out, keys, cellsFn) {
        return out.split("\n").filter(l => l.indexOf("|") >= 0).map(l => {
            const p = l.split("|")
            const d = {}
            keys.forEach((k, i) => d[k] = (p[i] || "").trim())
            return { cells: cellsFn ? cellsFn(d) : keys.map(k => d[k]), data: d }
        })
    }
    function kvRows(out) {
        return out.split("\n").filter(l => l.indexOf("|") > 0).map(l => {
            const i = l.indexOf("|")
            return { cells: [l.slice(0, i), l.slice(i + 1)], data: { key: l.slice(0, i), value: l.slice(i + 1) } }
        })
    }
    function fmtUsec(us) {
        if (!us) return "-"
        return Qt.formatDateTime(new Date(us / 1000), "yyyy-MM-dd HH:mm")
    }
    function fmtLeft(us) {
        if (!us) return "-"
        let s = Math.round((us / 1000 - Date.now()) / 1000)
        const neg = s < 0
        s = Math.abs(s)
        const txt = s >= 86400 ? Math.floor(s / 86400) + "d" : s >= 3600 ? Math.floor(s / 3600) + "h" : s >= 60 ? Math.floor(s / 60) + "m" : s + "s"
        return neg ? txt + " ago" : "in " + txt
    }

    // ------------------------------------------------------------------ installed tools
    property var tools: []
    readonly property var probe: ["fastfetch", "podman", "docker", "incus", "virsh", "virt-manager", "virt-viewer",
        "smartctl", "btrfs", "snapper", "btrfs-assistant", "cryptsetup", "partitionmanager", "gparted", "ufw", "nft", "sensors",
        "lsusb", "lspci", "checkupdates", "paccache", "powerprofilesctl", "upower", "udisksctl", "iostat"]
    Process {
        id: toolProbe
        running: true
        command: ["sh", "-c", "for t in " + root.probe.join(" ") + "; do command -v \"$t\" >/dev/null 2>&1 && echo \"$t\"; done"]
        stdout: StdioCollector { onStreamFinished: root.tools = text.split("\n").filter(s => s !== "") }
    }
    onToolsChanged: if (Ui.admin && !pane.rootQuery) reload(true)

    // ------------------------------------------------------------------ categories
    property var opt: ({ scope: "system", prio: "3", accounts: "users", engine: "", virt: "qemu:///system", traceHost: "1.1.1.1" })
    function setOpt(key, value) {
        const o = Object.assign({}, opt)
        o[key] = value
        opt = o
        rowIndex = 0
        rows = []
        reload(false)
    }

    CatOverview { id: cOverview; admin: root }
    CatUnits { id: cUnits; admin: root }
    CatProcesses { id: cProcesses; admin: root }
    CatDisks { id: cDisks; admin: root }
    CatContainers { id: cContainers; admin: root }
    CatVirt { id: cVirt; admin: root }
    CatModels { id: cModels; admin: root }
    CatNetwork { id: cNetwork; admin: root }
    CatFirewall { id: cFirewall; admin: root }
    CatUsers { id: cUsers; admin: root }
    CatPackages { id: cPackages; admin: root }
    CatHardware { id: cHardware; admin: root }
    CatDiag { id: cDiag; admin: root }
    CatKernel { id: cKernel; admin: root }
    CatLogs { id: cLogs; admin: root }
    CatPower { id: cPower; admin: root }
    CatSnapshots { id: cSnapshots; admin: root }

    function mergedCategory(key, label, defs) {
        const views = []
        for (const def of defs) {
            if (!def) continue
            const source = def.views || [def]
            for (const view of source) {
                const copy = Object.assign({}, view)
                // Actions that belonged to the old category follow each of its panes,
                // rather than leaking into unrelated panes in the merged category.
                copy.globalActions = (def.views ? (def.globalActions || []) : []).concat(view.globalActions || [])
                views.push(copy)
            }
        }
        return { key: key, label: label, views: views }
    }

    readonly property var systemCategory: mergedCategory("system", "SYSTEM", [cUnits.def, cKernel.def, cLogs.def])
    readonly property var storageCategory: mergedCategory("storage", "STORAGE", [cDisks.def, cSnapshots.def])
    readonly property var computeCategory: mergedCategory("compute", "COMPUTE", [cContainers.def, cVirt.def, cModels.def])
    readonly property var networkCategory: mergedCategory("network", "NETWORK", [cNetwork.def, cFirewall.def])
    readonly property var hardwareCategory: mergedCategory("hardware", "HARDWARE", [cHardware.def, cDiag.def, cPower.def])

    readonly property var categories: [
        cOverview.def, systemCategory, cProcesses.def, storageCategory, computeCategory,
        networkCategory, cUsers.def, cPackages.def, hardwareCategory
    ].filter(c => !!c)

    function categoryIndexFor(key) {
        return categories.findIndex(c => c.key === key || (c.views || []).some(v => v.key === key))
    }

    // ------------------------------------------------------------------ view state
    property int catIndex: 0
    readonly property var cat: categories[catIndex] || ({ key: "", label: "", columns: [] })
    property var viewByCat: ({})
    readonly property var views: cat.views || [cat]
    readonly property int viewIndex: Math.min(views.length - 1, viewByCat[cat.key] || 0)
    readonly property var pane: views[viewIndex] || cat

    function available(v) { return !v.requires || v.requires.some(t => tools.indexOf(t) >= 0) }
    function when(a) { return !a.when || a.when() }

    readonly property bool paneAvailable: available(pane)
    readonly property bool textView: pane.view === "text"
    readonly property bool customView: pane.view === "diag"     // panes drawn by their own QML view
    readonly property var columns: pane.columns || []
    readonly property var rowActions: paneAvailable ? (pane.rowActions || []).filter(when) : []
    readonly property var globalActions: {
        const own = cat.views ? (cat.globalActions || []) : []
        return own.concat(paneAvailable ? (pane.globalActions || []) : []).filter(when)
    }

    property var rows: []
    property string text: ""        // text-view output
    property string textAnsi: ""    // the same with its colours (the text view paints them)
    property string info: ""        // short status in the header (e.g. "ufw active")
    property string hint: ""
    property string filter: ""
    readonly property var filtered: {
        const f = filter.trim().toLowerCase()
        if (f === "") return rows
        return rows.filter(r => r.cells.join(" ").toLowerCase().indexOf(f) >= 0)
    }
    property int rowIndex: 0        // -1: what was selected is gone from the list, and nothing is until you pick
    property int lastRow: 0         // where it stood, for the arrows to go on from
    readonly property var selected: rowIndex >= 0 && filtered.length > rowIndex ? filtered[rowIndex] : null
    readonly property string selectedId: selected ? rowId(selected) : ""

    // What a row is, whatever its place and its changing figures (cpu, state): a refresh sorts the list anew and the
    // selection stays with the thing, never with the line. Rows with none of these are told apart by their cells.
    readonly property var idFields: ["pid", "comm", "unit", "path", "id", "target", "source", "bus", "addr", "name", "type", "repo", "tag", "file", "url", "pkg", "num", "to", "ident"]
    function rowId(row) {
        const d = row.data || {}
        const own = idFields.filter(k => d[k] !== undefined && d[k] !== "").map(k => k + "=" + d[k])
        return own.length > 0 ? own.join("\n") : row.cells.join("\n")
    }
    // the place of `was` (a row of the list before) in `list`; of several alike, the same cells, then the nearest; -1: gone
    function placeOf(was, list, near) {
        const id = rowId(was), cells = was.cells.join("\n")
        let best = -1, bestSame = false
        for (let i = 0; i < list.length; i++) {
            if (rowId(list[i]) !== id) continue
            const same = list[i].cells.join("\n") === cells
            if (best < 0 || (same && !bestSame) || (same === bestSame && Math.abs(i - near) < Math.abs(best - near))) { best = i; bestSame = same }
        }
        return best
    }
    property bool loading: false
    property var prompt: null       // { action, isRow, data } while waiting for input

    function resetPane() {
        rows = []
        text = ""
        textAnsi = ""
        info = ""
        filter = ""
        rowIndex = 0
        prompt = null
        hint = ""
    }

    function selectCategory(i) {
        if (i < 0 || i >= categories.length) return
        catIndex = i
        resetPane()
        enterPane()
    }

    // straight to a pane by its key (a button in one view that leads to another; IPC)
    function goTo(key) {
        const c = categoryIndexFor(key)
        if (c < 0) return false
        if (c !== catIndex) selectCategory(c)
        const v = views.findIndex(x => x.key === key)
        if (v >= 0 && v !== viewIndex) selectView(v)
        return true
    }
    function selectView(i) {
        if (i < 0 || i >= views.length) return
        const m = Object.assign({}, viewByCat)
        m[cat.key] = i
        viewByCat = m
        resetPane()
        enterPane()
    }

    function enterPane() {
        if (!paneAvailable) { hint = "requires " + pane.requires.join(" or ") + " — not installed"; return }
        if (pane.rootQuery) { hint = pane.hint || "this view needs root — press ^R to load"; return }
        reload(false)
    }

    function reload(quiet) {
        const c = pane
        if (!available(c)) return
        loading = true
        hint = ""
        run(c.query(), {
            quiet: quiet,
            echo: false,
            done: (out, code) => {
                if (pane !== c) return
                loading = false
                if (c.view === "text") { text = stripAnsi(out); textAnsi = out; return }
                if (c.info) info = c.info(out)
                const was = selected
                if (rowIndex >= 0) lastRow = rowIndex
                rows = c.parse(out)
                if (was) rowIndex = placeOf(was, filtered, lastRow)
                if (rows.length === 0) hint = code !== 0 ? "query failed (exit " + code + ") — see terminal" : (c.empty || "")
                if (rowIndex >= filtered.length) rowIndex = Math.max(0, filtered.length - 1)
            }
        })
    }

    function moveRow(delta) {
        if (filtered.length === 0) return
        const from = rowIndex >= 0 ? rowIndex : delta > 0 ? lastRow - 1 : lastRow      // the row that took the gone one's place
        rowIndex = Math.max(0, Math.min(filtered.length - 1, from + delta))
    }

    function trigger(action, isRow) {
        if (action.js) { write("info", "# " + action.label); action.js(isRow && selected ? selected.data : null); return }
        const data = isRow ? (selected ? selected.data : null) : null
        if (isRow && !data) return
        if (action.input) { prompt = { action: action, isRow: isRow, data: data }; return }
        execute(action, data, "")
    }

    function submitPrompt(value) {
        const p = prompt
        prompt = null
        if (!p || String(value).trim() === "") return
        execute(p.action, p.data, String(value).trim())
    }
    function cancelPrompt() { prompt = null }

    function execute(action, data, value) {
        if (action.setOpt) { setOpt(action.setOpt, value); return }
        const cmd = action.cmd(data, value)
        const c = pane
        const after = () => { if (!action.ro && pane === c && (!c.rootQuery || action.reloadRoot)) reload(true) }
        if (AdminTerm.available) {
            write(action.ro ? "cmd" : "act", "$ " + cmd + "   (log shell)")
            AdminTerm.switchTo("log")
            AdminTerm.run("log", ttyCmd(cmd), after)
            return
        }
        if (action.terminal) { runInTerminal(cmd); return }
        run(cmd, { action: !action.ro, done: after })
    }

    function runUserCommand(cmd) {
        if (cmd.trim() === "") return
        if (cmd.trim() === "clear") { clearLog(); return }
        // typed by you, in your shell's syntax: straight into your SHELL pane
        if (AdminTerm.available) { AdminTerm.switchTo("user"); AdminTerm.send("user", cmd, true); AdminTerm.tty.focus(); return }
        // fallback log without a tty: TUIs open a terminal, sudo gets a password dialog
        if (Jobs.interactive(cmd)) { Quickshell.execDetached(termWords().concat(["-e", Jobs.userShell, "-c", cmd])); return }
        Jobs.run(cmd, "", true)
    }

    // auto refresh (e.g. processes, containers) while the panel is open, without spamming the terminal
    Timer {
        interval: root.pane.autoRefresh > 0 ? root.pane.autoRefresh : 1000
        running: Ui.admin && root.pane.autoRefresh > 0 && root.prompt === null && root.paneAvailable
        repeat: true
        onTriggered: if (!root.loading) root.reload(true)
    }
}
