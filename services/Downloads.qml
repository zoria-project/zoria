// Downloads.qml — download queue: yt-dlp (video/audio sites), aria2c or curl (plain files).
// Runs Config.downloadParallel jobs at a time into ~/<Config.downloadDir>; also lists
// unfinished browser downloads (*.part, *.crdownload) sitting in that folder.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config
import "DownloadProgress.js" as Progress
import "DownloadRange.js" as Range

Singleton {
    id: root

    readonly property string dir: Quickshell.env("HOME") + "/" + Config.downloadDir
    property var tools: []
    function has(t) { return tools.indexOf(t) >= 0 }

    // { id, url, mode, tool, title, pct, speed, eta, size, status: queued|running|cancelling|done|failed|cancelled, file, lines, proc }
    property string pendingUrl: ""
    property var jobs: []
    property int nextId: 1
    property int rev: 0
    readonly property int runningCount: jobs.filter(j => isActive(j)).length
    readonly property int queuedCount: jobs.filter(j => j.status === "queued").length
    property var browser: []          // [{ name, size }]

    function touch() { rev++; jobs = jobs.slice() }

    // SIPHON as an application (ROADMAP Open work 7.4): the queue and its downloaders stay here in the shell (the bar's
    // chip, DRAGNET's reports, INDEX's links); the application shows the queue (services/HostedMirror.qml) and sends
    // what is clicked. A job goes by its id.
    HostedMirror {
        id: mirror
        key: "dl"
        state: { root.rev; return { jobs: root.jobs.map(j => Object.assign({}, j, { proc: null })), pendingUrl: root.pendingUrl } }
        onReceived: s => {
            root.jobs = s.jobs || []
            root.rev++
            if (s.pendingUrl !== root.shellUrl) { root.shellUrl = s.pendingUrl || ""; if (root.shellUrl !== "") root.pendingUrl = root.shellUrl }
        }
    }
    property string shellUrl: ""                // the application: the link the shell last handed over
    onPendingUrlChanged: if (mirror.inApp && mirror.synced && !mirror.applying && pendingUrl === "") mirror.forward("takeUrl")      // the panel took it
    function byId(id) { return jobs.find(x => x.id === id) || null }
    function fromApp(fn, a) {
        const opt = v => v === null || v === undefined ? undefined : v
        switch (fn) {
        case "add": add(a[0], a[1], opt(a[2]), opt(a[3])); break
        case "cancel": if (byId(a[0])) cancel(byId(a[0])); break
        case "retry": if (byId(a[0])) retry(byId(a[0])); break
        case "forget": if (byId(a[0])) forget(byId(a[0])); break
        case "clearFinished": clearFinished(); break
        case "takeUrl": pendingUrl = ""; break
        default: return false
        }
        return true
    }
    function q(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'" }

    // plain file links go to aria2c/curl, everything else to yt-dlp when it is installed
    readonly property var fileRe: /\.(iso|img|zip|7z|rar|tar|gz|xz|zst|bz2|exe|msi|deb|rpm|appimage|pkg|pdf|epub|mp3|flac|ogg|wav|jpg|jpeg|png|gif|webp|torrent|apk|dmg|bin)(\?.*)?$/i
    function pickTool(url, mode) {
        if (mode === "video" || mode === "audio") return has("yt-dlp") ? "yt-dlp" : ""
        if (mode === "file") return has("aria2c") ? "aria2c" : "curl"
        if (/^magnet:|\.torrent(\?|$)/i.test(url)) return has("aria2c") ? "aria2c" : ""
        if (fileRe.test(url) || !has("yt-dlp")) return has("aria2c") ? "aria2c" : "curl"
        return "yt-dlp"
    }

    function clipOfLink(url) { return Range.ofLink(url) }
    function clipRange(from, to) {
        if (!has("yt-dlp") || !has("ffmpeg")) return { error: "Clips require yt-dlp and ffmpeg" }
        return Range.parse(from, to)
    }

    function add(url, mode, from, to) {
        url = String(url || "").trim()
        if (!/^(https?|ftp|magnet):/i.test(url)) return false
        const m = mode || "auto"
        const clip = from !== undefined || to !== undefined ? clipRange(from, to) : null
        if (clip && (clip.error || m === "file" || !/^https?:\/\//i.test(url))) return false
        if (mirror.inApp) return mirror.forward("add", [url, m, from === undefined ? null : from, to === undefined ? null : to])
        const tool = clip ? "yt-dlp" : pickTool(url, m)
        const job = { id: nextId++, url: url, mode: m, clip: clip, tool: tool, title: url.replace(/^https?:\/\//, "").slice(0, 80),
                      pct: -1, speed: "", eta: "", size: "", status: tool === "" ? "failed" : "queued", file: "",
                      lines: tool === "" ? ["no tool for this link (install yt-dlp / aria2)"] : [], proc: null }
        jobs = jobs.concat([job])
        pump()
        return true
    }

    function commandFor(j) {
        if (j.tool === "yt-dlp") return Range.mediaCommand(dir, j)
        if (j.tool === "aria2c")
            return ["aria2c", "--dir=" + dir, "--summary-interval=1", "--console-log-level=warn", "--download-result=hide",
                    "--seed-time=0", "--auto-file-renaming=true", j.url]
        // curl: progress bar on stderr, one update per \r
        return ["sh", "-c", "mkdir -p " + q(dir) + " && cd " + q(dir) + " && curl -fL --remote-name --remote-header-name --progress-bar -w 'FILE %{filename_effective}\\n' " + q(j.url)]
    }

    // Give each downloader its own process group. The supervisor receives the
    // Process signal and stops the entire group, including ffmpeg or curl.
    function supervised(argv) {
        return ["bash", "--noprofile", "--norc", "-c", [
            'set -m',
            'stop() {',
            '  trap "" TERM INT HUP',
            '  local pg=$!',
            '  if [[ -n "$pg" ]]; then',
            '    kill -TERM -- "-$pg" 2>/dev/null',
            '    for ((i=0;i<20;i++)); do',
            '      kill -0 -- "-$pg" 2>/dev/null || break',
            '      sleep 0.1',
            '    done',
            '    kill -KILL -- "-$pg" 2>/dev/null || true',
            '    wait "$pg" 2>/dev/null',
            '  fi',
            '  exit 143',
            '}',
            'trap stop TERM INT HUP',
            '"$@" &',
            'set +m',
            'wait "$!"'
        ].join("\n"), "siphon"].concat(argv)
    }

    function pump() {
        if (mirror.inApp) return                // only the shell downloads
        let slots = Math.max(1, Config.downloadParallel) - runningCount
        for (const j of jobs) {
            if (slots <= 0) break
            if (j.status !== "queued") continue
            j.status = "running"
            const p = procComp.createObject(root)
            // createObject initial properties copy JS objects. Keep the queue entry by reference.
            p.job = j
            j.proc = p
            p.command = supervised(commandFor(j))
            p.running = true
            slots--
        }
        touch()
    }

    function onLine(j, line) {
        if (j.status !== "running") return
        line = String(line).replace(/\x1b\[[0-9;]*[A-Za-z]/g, "").trim()
        if (line === "") return
        let m
        const progress = Progress.parse(line)
        if (progress) {
            Object.assign(j, progress)
        } else if ((m = line.match(/^TITLE (.+)$/))) {
            j.title = m[1]
        } else if ((m = line.match(/^FILE (.+)$/))) {
            j.file = m[1].indexOf("/") === 0 ? m[1] : dir + "/" + m[1]
            if (j.tool !== "yt-dlp") j.title = m[1].split("/").pop()
        } else if ((m = line.match(/Download complete:\s+(.+)$/))) {
            j.file = m[1]; j.title = m[1].split("/").pop()
        } else {
            j.lines.push(line)
            if (j.lines.length > 60) j.lines.splice(0, j.lines.length - 60)
        }
        if (!flush.running) flush.start()
    }

    signal ended(string status)       // done | failed (services/Cables.qml)
    function finished(j, code) {
        if (j.status === "cancelling") {
            j.status = "cancelled"
            j.pct = -1
        } else if (code === 0) {
            j.status = "done"; j.pct = 1; j.eta = ""; j.speed = ""
            Quickshell.execDetached(["notify-send", "-a", "ZORIA", "-i", "folder-download",
                "DOWNLOADED // " + j.title, j.file || dir])
        } else {
            j.status = "failed"
            const last = j.lines.length ? j.lines[j.lines.length - 1] : "exit " + code
            Quickshell.execDetached(["notify-send", "-a", "ZORIA", "-u", "critical", "-i", "dialog-error",
                "DOWNLOAD FAILED // " + j.title, last])
        }
        j.speed = ""; j.eta = ""
        j.proc = null
        if (j.status === "done" || j.status === "failed") ended(j.status)
        pump()
    }

    // A download another program runs and reports here (DRAGNET's, over IPC: download report …): listed with the others,
    // its progress as told. SIPHON cannot stop it; RETRY fetches the link again with SIPHON's own tools.
    function report(key, title, url, pct, size, status, file) {
        let j = jobs.find(x => x.key === key)
        if (!j) {
            j = { id: nextId++, key: key, url: url, mode: "auto", tool: String(key).split(":")[0], title: title || url, pct: -1, speed: "",
                  eta: "", size: "", status: "running", file: "", lines: [], proc: null }
            jobs = jobs.concat([j])
        }
        if (title) j.title = title
        j.pct = Progress.fraction(pct, status)
        j.size = size || j.size
        const over = j.status !== status && (status === "done" || status === "failed")
        if (status === "done" || status === "failed" || status === "cancelled") j.status = status
        if (file) j.file = file
        touch()
        if (over) ended(status)
    }
    function external(j) { return !!j.key }
    function isActive(j) { return j.status === "running" || j.status === "cancelling" }
    function pending(j) { return isActive(j) || j.status === "queued" }
    function cancel(entry) {
        if (mirror.forward("cancel", [entry.id])) return
        const j = jobs.find(x => x.id === entry.id)
        if (!j || external(j)) return
        if (j.status === "queued") {
            j.status = "cancelled"
        } else if (j.status === "running" && j.proc) {
            j.status = "cancelling"
            j.speed = ""; j.eta = ""
            if (j.proc.processId) j.proc.signal(15)
        } else return
        touch()
    }
    function retry(entry) {
        if (mirror.forward("retry", [entry.id])) return
        const j = jobs.find(x => x.id === entry.id)
        if (!j || (j.status !== "failed" && j.status !== "cancelled")) return
        if (j.key) { j.key = ""; j.tool = pickTool(j.url, "auto") }      // reported by another program: SIPHON fetches it itself now
        j.status = "queued"; j.pct = -1; j.speed = ""; j.eta = ""; j.size = ""; j.file = ""; j.lines = []; pump()
    }
    function forget(j) { if (mirror.forward("forget", [j.id])) return; jobs = jobs.filter(x => x.id !== j.id || pending(x)) }
    function clearFinished() { if (mirror.forward("clearFinished")) return; jobs = jobs.filter(j => pending(j)) }
    function openFile(j) { Quickshell.execDetached(["xdg-open", j.file || dir]) }
    function showInFolder(j) {
        if (j.file) Icons.openFolder(j.file, true)
        else Icons.openFolder(dir)
    }

    Timer { id: flush; interval: 250; onTriggered: root.rev++ }

    Component {
        id: procComp
        Process {
            id: p
            property var job
            onStarted: { if (job.status === "cancelling") p.signal(15) }
            stdout: SplitParser { onRead: data => root.onLine(p.job, data) }
            stderr: SplitParser { splitMarker: "\r"; onRead: data => { for (const l of String(data).split("\n")) root.onLine(p.job, l) } }
            onExited: (code, status) => { if (p.job.proc === p) root.finished(p.job, code); p.destroy() }
        }
    }

    Process {
        running: true
        command: ["sh", "-c", "for t in yt-dlp aria2c curl ffmpeg; do command -v $t >/dev/null 2>&1 && echo $t; done"]
        stdout: StdioCollector { onStreamFinished: root.tools = text.split("\n").filter(s => s !== "") }
    }

    // unfinished browser downloads in the download folder
    Process {
        id: browserProc
        command: ["sh", "-c", "cd " + root.q(root.dir) + " 2>/dev/null && find . -maxdepth 1 -type f \\( -name '*.part' -o -name '*.crdownload' -o -name '*.download' \\) -printf '%s\\t%f\\n'"]
        stdout: StdioCollector {
            onStreamFinished: root.browser = text.split("\n").filter(l => l.indexOf("\t") > 0)
                .map(l => ({ size: Number(l.split("\t")[0]), name: l.split("\t").slice(1).join("\t") }))
        }
    }
    Timer {
        interval: 2000
        repeat: true
        running: Panels.isOpen("dl") && !Panels.hosted("dl")         // hosted: the application looks itself
        triggeredOnStart: true
        onTriggered: if (!browserProc.running) browserProc.running = true
    }
}
