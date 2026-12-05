// Locket.qml — LOCKET, the passwords and the keys (PRESETS D43; Logins, OTP Codes, Keys: Encrypted, Tucked away).
// The user's picks: the Secret Service only (KWallet, gnome-keyring, or KeePassXC serving it); the panel
// (modules/panels/LocketPanel.qml) and the launcher's "*"; read, copy, add, change and generate. The keys, SHARDS, are
// read only: ssh-agent's, the public keys in ~/.ssh, gpg's, with their fingerprints and how long they are valid.
//
// No cryptography of its own, and no secret in here: scripts/locket.sh moves a password from the keyring through a
// pipe to the clipboard (wl-copy --sensitive, kept out of the clipboard history, taken off again after
// Config.locketClearSecs), or from the panel's password field on stdin to the keyring. What this file holds are labels,
// attributes and times; the IPC state gives less (the label, the service, the login).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string script: Quickshell.shellPath("scripts/locket.sh")

    // ------------------------------------------------------------------ the passwords: what is known about them
    property bool service: true                  // a Secret Service answered
    property bool loading: false
    property var collections: []                 // [{ path, label, locked }]
    property var items: []                       // [{ path, collection, label, attrs, user, site, group, created, modified, locked }]
    property string status: ""                   // the last word, for the panel ("" = nothing to say)
    property double readAt: 0
    property string page: "passwords"           // the panel's tab: passwords | shards
    property string chosen: ""                  // the path of the entry the panel shows

    readonly property var userKeys: ["username", "user", "UserName", "login", "account", "email", "username_value"]
    readonly property var siteKeys: ["url", "URL", "origin_url", "signon_realm", "server", "host", "domain", "origin", "service"]
    function pick(attrs, keys) {
        for (const k of keys) if (attrs[k]) return String(attrs[k])
        return ""
    }
    function collectionLabel(path) {
        const c = collections.find(c => c.path === path)
        return c ? c.label : ""
    }
    function make(path, p) {
        const attrs = p[1] || {}
        const coll = path.substring(0, path.lastIndexOf("/"))
        const kp = String(attrs.Path || "")                            // KeePassXC: the entry's group
        return {
            path: path, collection: coll, label: String(p[0] || ""), attrs: attrs,
            user: pick(attrs, userKeys), site: pick(attrs, siteKeys),
            group: kp.indexOf("/") > 0 ? kp.split("/")[0] : (attrs.application ? String(attrs.application) : ""),
            created: Number(p[2] || 0) * 1000, modified: Number(p[3] || 0) * 1000, locked: !!p[4]
        }
    }
    function take(lines) {
        const cols = [], its = []
        let svc = false
        for (const l of lines) {
            let r
            try { r = JSON.parse(l) } catch (e) { continue }
            if (r.service !== undefined) svc = !!r.service
            else if (r.collection) {
                const p = (r.props || []).map(x => x.data)
                cols.push({ path: r.collection, label: String(p[0] || r.collection.split("/").pop()), locked: !!p[1] })
            } else if (r.item) its.push(make(r.item, (r.props || []).map(x => x.data)))
        }
        service = svc
        collections = cols
        items = its.sort((a, b) => a.label.localeCompare(b.label))
        readAt = Date.now()
        loading = false
    }
    // what the search finds: label, login, site, group
    function find(q) {
        const f = String(q || "").trim().toLowerCase()
        if (f === "") return items
        return items.filter(i => (i.label + " " + i.user + " " + i.site + " " + i.group).toLowerCase().indexOf(f) >= 0)
    }
    function refresh() {
        if (lister.running) return
        lister.lines = []
        loading = true
        lister.running = true
    }
    function refreshSoon() { if (Date.now() - readAt > 15000) refresh() }
    Process {
        id: lister
        property var lines: []
        command: ["sh", root.script, "items"]
        stdout: SplitParser { onRead: line => lister.lines.push(line) }
        onExited: root.take(lines)
    }

    // the attributes as the script takes them: name value name value ...
    function pairs(attrs) {
        const out = []
        for (const k of Object.keys(attrs).sort()) out.push(k, String(attrs[k]))
        return out
    }

    // ------------------------------------------------------------------ the clipboard: a password on it, for a while
    readonly property int clearSecs: Config.locketClearSecs
    property bool holding: false
    property string heldLabel: ""
    property double heldUntil: 0
    property bool asking: false                  // waiting for the keyring (it may be asking for its own password)
    property var pending: null                   // the next copy, while the last one lets go
    function copy(item) {
        if (!item) return
        start({ label: item.label, command: ["sh", script, "copy", String(clearSecs)].concat(pairs(item.attrs)) })
    }
    // a new password for an entry (or a new entry), into the keyring and onto the clipboard
    function generate(label, collection, attrs) {
        start({ label: label, command: ["sh", script, "generate", String(Config.locketLength), Config.locketSymbols ? "symbols" : "letters",
                                        String(clearSecs), label, collection || ""].concat(pairs(attrs)) })
    }
    function start(job) {
        if (holder.running) {                    // the last one lets go first (the script empties the clipboard)
            pending = job
            clearNow()
            return
        }
        heldLabel = job.label
        status = ""
        asking = true
        holder.command = job.command
        holder.running = true
    }
    function clearNow() { Quickshell.execDetached(["sh", script, "clear"]) }
    // a login is no secret: an ordinary copy, kept by the clipboard history like any other
    function copyUser(item) { if (item && item.user !== "") Quickshell.execDetached(["wl-copy", "--", item.user]) }
    Process {
        id: holder
        stdout: SplitParser {
            onRead: line => {
                const w = line.split(" ")
                if (w[0] === "stored") { root.status = "saved in the keyring"; root.refresh() }
                else if (w[0] === "copied") {
                    root.asking = false
                    root.holding = true
                    root.heldUntil = Date.now() + Number(w[1] || root.clearSecs) * 1000
                } else if (w[0] === "cleared") root.holding = false
                else if (w[0] === "failed") {
                    root.asking = false
                    root.status = w[1] === "lookup" ? "nothing came from the keyring (locked, or its question was dismissed)"
                                : w[1] === "no-clipboard" ? "the clipboard needs wl-copy with --sensitive (wl-clipboard 2.2)"
                                : w[1] === "store" ? "the keyring did not take it"
                                : "could not make a password"
                }
            }
        }
        onExited: {
            root.asking = false
            root.holding = false
            if (root.pending) { const j = root.pending; root.pending = null; root.start(j) }
        }
    }

    // ------------------------------------------------------------------ a password typed in the panel, into the keyring
    // it goes on the script's stdin the moment it starts and is forgotten here; the field is emptied by the panel
    property string typed: ""
    function store(label, collection, attrs, secret) {
        if (storer.running || secret === "") return false
        typed = secret
        storer.command = ["sh", script, "store", label, collection || ""].concat(pairs(attrs))
        storer.stdinEnabled = true
        storer.running = true
        return true
    }
    Process {
        id: storer
        stdinEnabled: true
        onStarted: { write(root.typed); root.typed = ""; stdinEnabled = false }
        stdout: SplitParser {
            onRead: line => {
                root.status = line === "stored" ? "saved in the keyring" : "the keyring did not take it"
                if (line === "stored") root.refresh()
            }
        }
        onExited: root.typed = ""
    }
    // a new entry: its attributes, the way LOCKET's own entries are found again
    function entryAttrs(label, user, site) {
        const a = { application: "revish-locket", title: label }
        if (user !== "") a.username = user
        if (site !== "") a.url = site
        return a
    }

    function lockAll() {
        const open = collections.filter(c => !c.locked && !c.path.endsWith("/session")).map(c => c.path)
        if (open.length === 0) return
        locker.command = ["sh", script, "lock"].concat(open)
        locker.running = true
    }
    Process { id: locker; onExited: root.refresh() }

    // ------------------------------------------------------------------ SHARDS: the keys (public data only)
    property var ssh: []          // [{ name, fp, bits, type, comment, inAgent, file: "private" | "public" | "" }]
    property var gpg: []          // [{ keyid, fp, uid, validity, algo, bits, created, expires, caps, secret, subs: [...] }]
    property int agentState: -1   // ssh-add: 0 keys, 1 none, 2 no agent
    readonly property var expiring: {
        const out = [], now = Date.now(), days = Config.locketWarnDays
        const look = (k, who, part) => {
            if (!k.expires || k.validity === "r") return
            const d = Math.floor((k.expires * 1000 - now) / 86400000)
            if (d <= days) out.push({ who: who, part: part, days: d, fp: k.fp })
        }
        for (const k of gpg) {
            look(k, k.uid || k.keyid, "primary")
            for (const s of k.subs) look(s, k.uid || k.keyid, capsName(s.caps) + " subkey")
        }
        return out.sort((a, b) => a.days - b.days)
    }
    function capsName(c) {
        const n = []
        const l = String(c || "").toLowerCase()
        if (l.indexOf("s") >= 0) n.push("sign")
        if (l.indexOf("e") >= 0) n.push("encrypt")
        if (l.indexOf("a") >= 0) n.push("auth")
        if (l.indexOf("c") >= 0 && n.length === 0) n.push("certify")
        return n.join(" · ")
    }
    function unescapeUid(s) { return String(s).replace(/\\x([0-9a-fA-F]{2})/g, (m, h) => String.fromCharCode(parseInt(h, 16))) }
    function takeShards(lines) {
        const keys = {}, order = [], sec = {}, gl = []
        let mode = "", pubName = "", pubHas = "", cur = null, last = null
        const sshLine = /^(\d+) (\S+) (.*) \(([^)]+)\)$/
        for (const l of lines) {
            if (l === "#agent") { mode = "agent"; continue }
            if (l.startsWith("#agent-rc ")) { agentState = Number(l.slice(10)); continue }
            if (l.startsWith("#pub\t")) { const p = l.split("\t"); pubName = p[1]; pubHas = p[2]; mode = "pub"; continue }
            if (l === "#gpg") { mode = "gpg"; continue }
            if (l === "#gpgsec") { mode = "gpgsec"; continue }
            if (l === "#end") { mode = ""; continue }
            if (mode === "agent" || mode === "pub") {
                const m = l.match(sshLine)
                if (!m) continue
                const fp = m[2]
                if (!keys[fp]) { keys[fp] = { name: "", fp: fp, bits: Number(m[1]), type: m[4], comment: m[3], inAgent: false, file: "" }; order.push(fp) }
                if (mode === "agent") keys[fp].inAgent = true
                else { keys[fp].name = pubName; keys[fp].file = pubHas }
            } else if (mode === "gpg") {
                const f = l.split(":")
                const rec = { keyid: f[4], fp: "", validity: f[1], bits: Number(f[2]), algo: f[16] || f[3], created: Number(f[5] || 0), expires: Number(f[6] || 0), caps: f[11] }
                if (f[0] === "pub") { cur = Object.assign(rec, { uid: "", secret: "", subs: [] }); gl.push(cur); last = cur }
                else if (f[0] === "sub" && cur) { cur.subs.push(rec); last = rec }
                else if (f[0] === "fpr" && last && !last.fp) last.fp = f[9]
                else if (f[0] === "uid" && cur && !cur.uid) cur.uid = unescapeUid(f[9])
            } else if (mode === "gpgsec") {
                const f = l.split(":")
                sec[f[4]] = f[14] || "+"                         // + here, # not here, > on a card
            }
        }
        for (const k of gl) {
            k.secret = sec[k.keyid] || ""
            for (const s of k.subs) s.secret = sec[s.keyid] || ""
        }
        ssh = order.map(fp => { const k = keys[fp]; if (k.name === "") k.name = k.comment || k.type; return k })
        gpg = gl
        shardsLoading = false
    }
    property bool shardsLoading: false
    function refreshShards() {
        if (shardsProc.running) return
        shardsProc.lines = []
        shardsLoading = true
        shardsProc.running = true
    }
    Process {
        id: shardsProc
        property var lines: []
        command: ["sh", root.script, "shards"]
        stdout: SplitParser { onRead: line => shardsProc.lines.push(line) }
        onExited: root.takeShards(lines)
    }
}
