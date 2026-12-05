// Models.qml — the local AI models' downloads and setup (ROADMAP 28; SYSADMIN → COMPUTE, services/admin/CatModels.qml).
// What is on disk and what answers is NOX's to find (bin/revish-nox --models, services/Nox.qml), and starting one is
// Nox.startModel: built once, used by both. Here: getting a GGUF file from Hugging Face into the models folder (curl,
// resumable, a .part file until it is whole), and "set up": choosing llama-server's options for this machine from what
// the graphics card has free, then starting it. Nothing is asked of the network until SEARCH or DOWNLOAD is clicked.
// (No curly brace above the pragma: Quickshell stops looking for it at the first one.)
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    readonly property string home: Quickshell.env("HOME") || ""
    function expand(p) { return String(p).replace(/^~(?=\/|$)/, home) }
    readonly property string dir: expand(Config.noxDownloadDir || "~/models")
    // the folders models are looked for in besides the usual ones: the download folder, then the settings' own
    readonly property string folders: [dir].concat(String(Config.noxModelDirs).split(":").filter(s => s !== "").map(expand)).join(":")
    readonly property string base: (Quickshell.env("REVISH_HF_BASE") || "https://huggingface.co").replace(/\/$/, "")

    // ------------------------------------------------------------------ downloads
    property var jobs: []          // {id, repo, file, dest, total, state: downloading | done | failed | cancelled}
    property int seq: 0
    readonly property int running: jobs.filter(j => j.state === "downloading").length
    function job(dest) { return jobs.find(j => j.dest === dest) || null }
    function mark(id, state) { jobs = jobs.map(j => j.id === id ? Object.assign({}, j, { state: state }) : j) }
    // a file of a repository: only a plain name ends up on disk, whatever folder it had there
    function download(repo, file, total) {
        const name = String(file).split("/").pop()
        if (!/^[A-Za-z0-9._-]+\/[A-Za-z0-9._-]+$/.test(String(repo)) || !/^[A-Za-z0-9._-]+\.gguf$/.test(name) || String(file).indexOf("..") >= 0) return false
        const dest = dir + "/" + name
        if (jobs.some(j => j.dest === dest && j.state === "downloading")) return false
        const id = ++seq
        jobs = jobs.filter(j => j.dest !== dest).concat([{ id: id, repo: repo, file: file, dest: dest, total: total || 0, state: "downloading" }])
        const url = base + "/" + repo + "/resolve/main/" + String(file).split("/").map(encodeURIComponent).join("/") + "?download=true"
        fetcher.createObject(root, { jobId: id, command: ["sh", "-c",
            'mkdir -p "$(dirname "$2")" && curl -fL --retry 3 --retry-delay 2 -C - -o "$2.part" "$1" && mv -f "$2.part" "$2"', "sh", url, dest] })
        Nox.note("downloading the model " + name + " from " + repo)
        return true
    }
    function cancel(dest) { cancelled(dest) }
    signal cancelled(string dest)
    Component {
        id: fetcher
        Process {
            id: p
            property int jobId: 0
            running: true
            onExited: (code, status) => {
                const j = root.jobs.find(x => x.id === jobId)
                if (j && j.state === "downloading") root.mark(jobId, code === 0 ? "done" : "failed")
                if (code === 0) Nox.findModels()
                destroy()
            }
            property Connections stop: Connections {
                target: root
                function onCancelled(dest) {
                    const j = root.jobs.find(x => x.id === p.jobId)
                    if (j && j.dest === dest) { root.mark(p.jobId, "cancelled"); p.signal(15) }
                }
            }
        }
    }

    // ------------------------------------------------------------------ setup: llama-server's options for this machine
    // The whole model on the graphics card when it fits beside its context, else as many of its layers as there is room
    // for (a guess from the file's size: the count of layers is in the file, which is not read here), else the processor.
    function plan(sizeBytes, vramFreeMiB) {
        const size = sizeBytes / 1048576, room = vramFreeMiB - 1536           // MiB; the context and the rest need their share
        let ngl = -1                                                            // -1: no card to count on, leave it to llama-server
        if (vramFreeMiB > 0) ngl = room >= size * 1.08 ? 99 : Math.max(0, Math.floor(33 * room / (size * 1.08)))
        const ctx = vramFreeMiB > 0 && room < size * 1.08 + 2048 ? 8192 : 16384
        return { args: "--jinja -c " + ctx + (ngl >= 0 ? " -ngl " + ngl : ""), ngl: ngl, ctx: ctx,
                 why: vramFreeMiB <= 0 ? "no graphics card memory to count on: the processor, or what llama-server finds itself"
                    : ngl === 99 ? "the whole model fits on the graphics card (" + Math.round(vramFreeMiB) + " MiB free)"
                    : ngl > 0 ? "about " + ngl + " of its layers fit on the graphics card (" + Math.round(vramFreeMiB) + " MiB free), the rest on the processor"
                    : "the graphics card has no room for it: the processor" }
    }
    property string lastPlan: ""       // what the last setup decided, in words
    function setup(path, size, start) {
        if (probe.running) return
        probe.path = String(path); probe.size = size || 0; probe.start = !!start
        probe.running = true
    }
    Process {
        id: probe
        property string path: ""
        property double size: 0
        property bool start: false
        command: ["sh", "-c", "nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits 2>/dev/null | sort -n | tail -1; exit 0"]
        stdout: StdioCollector {
            onStreamFinished: {
                const free = parseInt(text.trim(), 10)
                const p = root.plan(probe.size, isFinite(free) ? free : 0)
                root.lastPlan = probe.path.split("/").pop() + ": " + p.args + " — " + p.why
                Nox.set("noxServerArgs", p.args)
                Nox.set("noxModelFile", probe.path)
                Nox.note("set up the model " + probe.path.split("/").pop() + " · " + p.args)
                if (probe.start) Nox.startModel(probe.path)
            }
        }
    }
}
