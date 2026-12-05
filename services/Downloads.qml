// Downloads.qml — download queue: yt-dlp (video/audio sites), aria2c or curl (plain files).
// Runs Config.downloadParallel jobs at a time into ~/<Config.downloadDir>; also lists
// unfinished browser downloads (*.part, *.crdownload) sitting in that folder.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string dir: Quickshell.env("HOME") + "/" + Config.downloadDir
    property var tools: []
    function has(t) { return tools.indexOf(t) >= 0 }

    // { id, url, mode, tool, title, pct, speed, eta, size, status: queued|running|done|failed|cancelled, file, lines, proc }
    property var jobs: []
    property int nextId: 1
    property int rev: 0
    readonly property int runningCount: jobs.filter(j => j.status === "running").length
    readonly property int queuedCount: jobs.filter(j => j.status === "queued").length
    property var browser: []          // [{ name, size }]

    function touch() { rev++; jobs = jobs.slice() }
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

    function add(url, mode) {
        url = String(url || "").trim()
        if (!/^(https?|ftp|magnet):/i.test(url)) return false
        const m = mode || "auto"
        const tool = pickTool(url, m)
        const job = { id: nextId++, url: url, mode: m, tool: tool, title: url.replace(/^https?:\/\//, "").slice(0, 80),
                      pct: 0, speed: "", eta: "", size: "", status: tool === "" ? "failed" : "queued", file: "",
                      lines: tool === "" ? ["no tool for this link (install yt-dlp / aria2)"] : [], proc: null }
        jobs = jobs.concat([job])
        pump()
        return true
    }

    function commandFor(j) {
        if (j.tool === "yt-dlp") {
            const audio = j.mode === "audio"
            return ["yt-dlp", "--newline", "--no-colors", "--no-playlist", "-P", dir, "-o", "%(title).180B.%(ext)s",
                    "--progress-template", "download:PROG %(progress._percent_str)s|%(progress._speed_str)s|%(progress._eta_str)s|%(progress._total_bytes_str)s",
                    "--print", "before_dl:TITLE %(title)s", "--print", "after_move:FILE %(filepath)s"]
                .concat(audio ? ["-x", "--audio-format", "mp3"] : []).concat([j.url])
        }
        if (j.tool === "aria2c")
            return ["aria2c", "--dir=" + dir, "--summary-interval=1", "--console-log-level=warn", "--download-result=hide",
                    "--seed-time=0", "--auto-file-renaming=true", j.url]
        // curl: progress bar on stderr, one update per \r
        return ["sh", "-c", "mkdir -p " + q(dir) + " && cd " + q(dir) + " && curl -fL --remote-name --remote-header-name --progress-bar -w 'FILE %{filename_effective}\\n' " + q(j.url)]
    }

    function pump() {
        let slots = Math.max(1, Config.downloadParallel) - runningCount
        for (const j of jobs) {
            if (slots <= 0) break
            if (j.status !== "queued") continue
            j.status = "running"
            const p = procComp.createObject(root, { job: j })
            j.proc = p
            p.command = commandFor(j)
            p.running = true
            slots--
        }
        touch()
    }

    function onLine(j, line) {
        line = String(line).replace(/\x1b\[[0-9;]*[A-Za-z]/g, "").trim()
        if (line === "") return
        let m
        if ((m = line.match(/^PROG\s+([\d.]+)%\|([^|]*)\|([^|]*)\|(.*)$/))) {
            j.pct = Number(m[1]) / 100; j.speed = m[2].trim(); j.eta = m[3].trim(); j.size = m[4].trim()
        } else if ((m = line.match(/^TITLE (.+)$/))) {
            j.title = m[1]
        } else if ((m = line.match(/^FILE (.+)$/))) {
            j.file = m[1].indexOf("/") === 0 ? m[1] : dir + "/" + m[1]
            if (j.tool !== "yt-dlp") j.title = m[1].split("/").pop()
        } else if ((m = line.match(/\[#\w+\s+([\d.]+\w+)\/([\d.]+\w+)\((\d+)%\).*?(?:DL:([\d.]+\w+))?(?:\s+ETA:(\w+))?\]/))) {
            j.pct = Number(m[3]) / 100; j.size = m[2]; j.speed = m[4] ? m[4] + "/s" : ""; j.eta = m[5] || ""
        } else if ((m = line.match(/Download complete:\s+(.+)$/))) {
            j.file = m[1]; j.title = m[1].split("/").pop()
        } else if ((m = line.match(/^#*\s*([\d.]+)%$/))) {
            j.pct = Number(m[1]) / 100
        } else {
            j.lines.push(line)
            if (j.lines.length > 60) j.lines.splice(0, j.lines.length - 60)
        }
        flush.restart()
    }

    function finished(j, code) {
        if (j.status === "cancelled") {
            j.speed = ""; j.eta = ""
        } else if (code === 0) {
            j.status = "done"; j.pct = 1; j.eta = ""; j.speed = ""
            Quickshell.execDetached(["notify-send", "-a", "ReviSH", "-i", "folder-download",
                "DOWNLOADED // " + j.title, j.file || dir])
        } else {
            j.status = "failed"
            const last = j.lines.length ? j.lines[j.lines.length - 1] : "exit " + code
            Quickshell.execDetached(["notify-send", "-a", "ReviSH", "-u", "critical", "-i", "dialog-error",
                "DOWNLOAD FAILED // " + j.title, last])
        }
        j.proc = null
        pump()
    }

    // A download another program runs and reports here (DRAGNET's, over IPC: download report …): listed with the others,
    // its progress as told. SIPHON cannot stop it; RETRY fetches the link again with SIPHON's own tools.
    function report(key, title, url, pct, size, status, file) {
        let j = jobs.find(x => x.key === key)
        if (!j) {
            j = { id: nextId++, key: key, url: url, mode: "auto", tool: String(key).split(":")[0], title: title || url, pct: 0, speed: "",
                  eta: "", size: "", status: "running", file: "", lines: [], proc: null }
            jobs = jobs.concat([j])
        }
        if (title) j.title = title
        j.pct = Math.max(0, Math.min(1, Number(pct) || 0))
        j.size = size || j.size
        if (status === "done" || status === "failed" || status === "cancelled") j.status = status
        if (file) j.file = file
        touch()
    }
    function external(j) { return !!j.key }
    function cancel(j) { if (j.status === "running" && j.proc) { j.status = "cancelled"; j.proc.signal(15) } else if (j.status === "queued") { j.status = "cancelled"; touch() } }
    function retry(j) {
        if (j.status !== "failed" && j.status !== "cancelled") return
        if (j.key) { j.key = ""; j.tool = pickTool(j.url, "auto") }      // reported by another program: SIPHON fetches it itself now
        j.status = "queued"; j.pct = 0; j.lines = []; pump()
    }
    function forget(j) { cancel(j); jobs = jobs.filter(x => x !== j) }
    function clearFinished() { jobs = jobs.filter(j => j.status === "running" || j.status === "queued") }
    function openFile(j) { Quickshell.execDetached(["xdg-open", j.file || dir]) }
    function showInFolder(j) {
        if (j.file) Quickshell.execDetached([Config.fileManager, "--select", j.file])
        else Quickshell.execDetached([Config.fileManager, dir])
    }

    Timer { id: flush; interval: 250; onTriggered: root.touch() }

    Component {
        id: procComp
        Process {
            id: p
            property var job
            stdout: SplitParser { onRead: data => root.onLine(p.job, data) }
            stderr: SplitParser { splitMarker: "\r"; onRead: data => { for (const l of String(data).split("\n")) root.onLine(p.job, l) } }
            onExited: (code, status) => { root.finished(p.job, code); p.destroy() }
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
        running: Panels.isOpen("dl")
        triggeredOnStart: true
        onTriggered: if (!browserProc.running) browserProc.running = true
    }
}
