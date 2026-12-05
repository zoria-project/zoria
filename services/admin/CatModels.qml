// CatModels.qml — COMPUTE's third part (ROADMAP 28): the local AI models and the servers that run them. What is on disk
// and what answers comes from bin/revish-nox --models, starting and stopping is services/Nox.qml (one implementation,
// NOX's panel uses the same), downloading and setting up is services/Models.qml. GET MODELS asks huggingface.co, and
// only when SEARCH… is used: nothing is sent there by opening the view.
import QtQuick
import Quickshell
import qs.config
import qs.services

QtObject {
    id: self
    required property var admin

    function q(s) { return admin.q(s) }
    readonly property string nox: q(Quickshell.shellPath("bin/revish-nox"))
    function gb(n) { return n >= 1073741824 ? (n / 1073741824).toFixed(1) + " GB" : Math.max(1, Math.round(n / 1048576)) + " MB" }
    // the listing every view starts from, then the processes and what each holds on the graphics card
    function listing() {
        return "REVISH_NOX_MORE_DIRS=" + q(Models.folders) + " " + nox + " --models --server " + q(Config.noxServer)
            + "; echo '#PS'; ps -eo pid=,rss=,args= | grep -E '[l]lama-server|[o]llama serve|nox_mock_server'"
            + "; echo '#GPU'; nvidia-smi --query-compute-apps=pid,used_memory --format=csv,noheader,nounits 2>/dev/null"
            + "; echo '#PART'; for f in " + q(Models.dir) + "/*.part; do [ -f \"$f\" ] && echo \"$(stat -c %s \"$f\") $f\"; done; true"
    }
    function read(out) {
        const parts = String(out).split(/^#(?:PS|GPU|PART)$/m)
        let found = {}
        try { found = JSON.parse(parts[0]) } catch (e) {}
        const gpu = {}
        for (const l of (parts[2] || "").split("\n")) { const m = l.match(/^\s*(\d+),\s*(\d+)/); if (m) gpu[m[1]] = parseInt(m[2], 10) }
        const procs = (parts[1] || "").split("\n").map(l => l.match(/^\s*(\d+)\s+(\d+)\s+(.*)$/)).filter(m => m)
            .map(m => ({ pid: m[1], rss: parseInt(m[2], 10) * 1024, args: m[3], port: (m[3].match(/--port[= ](\d+)/) || [])[1] || "", gpu: gpu[m[1]] || 0 }))
        const partial = (parts[3] || "").split("\n").map(l => l.match(/^(\d+) (.*)\.part$/)).filter(m => m).map(m => ({ dest: m[2], bytes: parseInt(m[1], 10) }))
        return { servers: found.servers || [], files: found.files || [], llama: found.llama_server || "", procs: procs, partial: partial }
    }
    function procOf(d, url) { const port = (String(url).match(/:(\d+)\/?$/) || [])[1] || ""; return d.procs.find(p => p.port !== "" && p.port === port) || null }

    readonly property var def: ({
        key: "ai", label: "AI",
        views: [
            // ---------------------------------------------------------------- the models on this computer
            {
                key: "aimodels", label: "AI MODELS", autoRefresh: 4000,
                empty: "no GGUF model here yet: GET MODELS downloads one",
                columns: [{ t: "STATE", w: 22 }, { t: "SIZE", w: 10 }, { t: "MODEL", w: 0 }],
                nameCol: 2,
                query: () => self.listing(),
                info: out => {
                    const d = self.read(out)
                    return (d.llama === "" ? "llama-server is not installed (the llama-cpp package) · " : "")
                        + (Nox.starting !== "" ? "starting " + Nox.starting + "… · " : "")
                        + (d.servers.length ? d.servers.length + " serving" : "nothing is serving") + " · " + Models.dir.replace(Quickshell.env("HOME") || "\u0000", "~")
                        + (Models.lastPlan !== "" ? " · " + Models.lastPlan : "")
                },
                parse: out => {
                    const d = self.read(out)
                    const rows = d.partial.map(p => {
                        const j = Models.job(p.dest)
                        const pct = j && j.total > 0 ? Math.floor(100 * p.bytes / j.total) + "%" : self.gb(p.bytes)
                        return { cells: [(j && j.state === "downloading" ? "downloading " : "stopped at ") + pct, j && j.total ? self.gb(j.total) : "", p.dest.split("/").pop()],
                                 data: { path: p.dest, name: p.dest.split("/").pop(), size: 0, partial: true } }
                    })
                    return rows.concat(d.files.map(f => {
                        const s = d.servers.find(x => String(x.model).replace(/\.gguf$/, "").split("/").pop() === f.name)
                        return { cells: [s ? "serving " + s.url.replace(/^https?:\/\//, "") : Config.noxModelFile === f.path ? "chosen for NOX" : "-", self.gb(f.size), f.name],
                                 data: { path: f.path, name: f.name, size: f.size, serving: !!s } }
                    }))
                },
                rowActions: [
                    { label: "SET UP AND START", js: r => { if (r && !r.partial) Models.setup(r.path, r.size, true) } },
                    { label: "START", js: r => { if (r && !r.partial) Nox.startModel(r.path) } },
                    { label: "SET UP", js: r => { if (r && !r.partial) Models.setup(r.path, r.size, false) } },
                    { label: "CANCEL DOWNLOAD", js: r => { if (r && r.partial) Models.cancel(r.path) } },
                    { label: "INFO", ro: true, cmd: r => "ls -lh " + self.q(r.path + (r.partial ? ".part" : "")) + "; file -b " + self.q(r.path + (r.partial ? ".part" : "")) + " | cut -c1-200" },
                    { label: "TO THE TRASH", confirm: true, danger: true, cmd: r => "gio trash " + self.q(r.path + (r.partial ? ".part" : "")) }
                ],
                globalActions: [
                    { label: "GET MODELS", js: () => admin.goTo("aiget") },
                    { label: "STOP MODEL", when: () => Nox.serving, js: () => Nox.stopModel() },
                    { label: "FOLDER", ro: true, cmd: () => "mkdir -p " + self.q(Models.dir) + " && " + admin.launch("xdg-open " + self.q(Models.dir)) },
                    { label: "GPU", ro: true, cmd: () => "nvidia-smi 2>/dev/null || echo 'no nvidia-smi here'" }
                ]
            },
            // ---------------------------------------------------------------- what is serving, and what it holds
            {
                key: "aiservers", label: "AI SERVERS", autoRefresh: 4000,
                empty: "no inference server answers on this computer",
                columns: [{ t: "ADDRESS", w: 24 }, { t: "CONTEXT", w: 9 }, { t: "PID", w: 8 }, { t: "MEMORY", w: 10 }, { t: "GPU", w: 10 }, { t: "MODEL", w: 0 }],
                nameCol: 5,
                query: () => self.listing(),
                info: () => "NOX uses " + Config.noxServer,
                parse: out => {
                    const d = self.read(out)
                    return d.servers.map(s => {
                        const p = self.procOf(d, s.url)
                        return { cells: [s.url.replace(/^https?:\/\//, "") + (String(Config.noxServer).replace(/\/$/, "") === s.url ? " ●" : ""), s.n_ctx ? String(s.n_ctx) : "-",
                                         p ? p.pid : "-", p ? self.gb(p.rss) : "-", p && p.gpu ? p.gpu + " MiB" : "-", s.model],
                                 data: { url: s.url, pid: p ? p.pid : "", model: s.model } }
                    })
                },
                rowActions: [
                    { label: "USE IN NOX", js: r => { if (r) Nox.useServer(r.url) } },
                    { label: "STOP", confirm: true, danger: true, cmd: r => r.pid ? "kill " + self.q(r.pid) : "echo 'its process is not known here'" },
                    { label: "PROPS", ro: true, cmd: r => "curl -fsS --max-time 5 " + self.q(r.url + "/props") + " | head -c 4000" }
                ],
                globalActions: [
                    { label: "MODELS", js: () => admin.goTo("aimodels") }
                ]
            },
            // ---------------------------------------------------------------- finding a model (huggingface.co, asked on purpose)
            {
                key: "aiget", label: "GET MODELS",
                empty: "SEARCH… asks huggingface.co for GGUF models (nothing is asked until then)",
                columns: [{ t: "DOWNLOADS", w: 11 }, { t: "LIKES", w: 7 }, { t: "UPDATED", w: 12 }, { t: "REPOSITORY", w: 0 }],
                nameCol: 3,
                query: () => admin.opt.hfQuery === undefined ? "true"
                    : "curl -fsS --max-time 25 -G " + self.q(Models.base + "/api/models") + " --data-urlencode " + self.q("search=" + admin.opt.hfQuery)
                      + " --data-urlencode filter=gguf --data-urlencode sort=downloads --data-urlencode direction=-1 --data-urlencode limit=40",
                info: () => admin.opt.hfQuery === undefined ? "" : "\"" + admin.opt.hfQuery + "\" at " + Models.base.replace(/^https?:\/\//, ""),
                parse: out => {
                    let j = []
                    try { j = JSON.parse(out) } catch (e) { return [] }
                    return (Array.isArray(j) ? j : []).map(m => ({
                        cells: [String(m.downloads || 0), String(m.likes || 0), String(m.lastModified || m.createdAt || "").slice(0, 10), m.id || m.modelId || "?"],
                        data: { repo: m.id || m.modelId || "" } }))
                },
                rowActions: [
                    { label: "FILES", js: r => { if (r && r.repo) { admin.goTo("aifiles"); admin.setOpt("hfRepo", r.repo) } } },      // in that order: the search is not asked again
                    { label: "PAGE", ro: true, cmd: r => admin.launch("xdg-open " + self.q(Models.base + "/" + r.repo)) }
                ],
                globalActions: [
                    { label: "SEARCH…", input: "what to look for (a model's name, for example qwen coder)", setOpt: "hfQuery" },
                    { label: "MODELS", js: () => admin.goTo("aimodels") }
                ]
            },
            {
                key: "aifiles", label: "FILES",
                empty: "pick a repository in GET MODELS first",
                columns: [{ t: "SIZE", w: 10 }, { t: "STATE", w: 14 }, { t: "FILE", w: 0 }],
                nameCol: 2,
                query: () => !admin.opt.hfRepo ? "true"
                    : "curl -fsS --max-time 25 " + self.q(Models.base + "/api/models/" + admin.opt.hfRepo + "/tree/main?recursive=true"),
                info: () => admin.opt.hfRepo ? admin.opt.hfRepo + " → " + Models.dir.replace(Quickshell.env("HOME") || "\u0000", "~") : "",
                parse: out => {
                    let j = []
                    try { j = JSON.parse(out) } catch (e) { return [] }
                    return (Array.isArray(j) ? j : []).filter(f => f.type === "file" && /\.gguf$/i.test(f.path) && !/mmproj/i.test(f.path))
                        .map(f => {
                            const size = (f.lfs && f.lfs.size) || f.size || 0
                            const job = Models.job(Models.dir + "/" + String(f.path).split("/").pop())
                            return { cells: [self.gb(size), job ? job.state : "-", f.path], data: { repo: admin.opt.hfRepo, file: f.path, size: size } }
                        })
                },
                rowActions: [
                    { label: "DOWNLOAD", js: r => { if (r && Models.download(r.repo, r.file, r.size)) admin.goTo("aimodels") } }
                ],
                globalActions: [
                    { label: "BACK", js: () => admin.goTo("aiget") },
                    { label: "MODELS", js: () => admin.goTo("aimodels") }
                ]
            }
        ]
    })
}
