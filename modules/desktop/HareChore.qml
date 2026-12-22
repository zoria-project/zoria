// HareChore.qml — what the rabbit does while your computer is at work (ROADMAP 226), drawn beside it: a long job is a kettle
// on a fire that grows, a download is something on the line of its rod. When it is over the kettle steams, or a shell hangs
// there, and a click opens the job or the folder. Nothing of it is kept.
import QtQuick
import Quickshell
import qs.config
import qs.components
import qs.services

Item {
    id: root
    property int pixel: 3
    property bool still: false                 // reduced motion
    property bool mirrored: false              // the rabbit stands at the left and looks right
    property bool working: false               // it is in its place: draw it
    property int under: 14                     // pixels from the rabbit's feet to the window's lower edge when it fishes
    readonly property int cells: kind === "rod" ? 27 : 21      // how much room it wants in front of the rabbit
    readonly property int shaft: Math.floor(under / pixel)     // how deep the hole is, in the rabbit's own pixels
    readonly property string kind: job && job.ended ? "kettle" : fish ? "rod" : job ? "kettle" : ""
    readonly property bool over: kind === "rod" ? fish.over : kind === "kettle" && !!job.ended
    readonly property bool good: kind !== "kettle" || !job.code
    readonly property bool big: kind === "kettle" && now - job.started >= 5 * soon * 1000
    readonly property string label: kind !== "kettle" || !over ? "" : job.label + "  " + clock((job.ended - job.started) / 1000) + "  " + (good ? "✓" : "✕")
    readonly property int hook: fish ? Math.round((shaft - 6) - (shaft - 15) * Math.max(0, Math.min(1, fish.pct))) : 0
    property real now: Date.now()
    // a job is worth a kettle after a minute; a test cannot wait that long, and does not see the machine's own builds
    readonly property bool testing: Quickshell.env("ZORIA_TEST") === "1"
    readonly property int soon: testing && Number(Quickshell.env("ZORIA_HARE_SOON")) || 60
    readonly property var builds: testing ? Jobs.builds.filter(b => b.folder.endsWith("/zoria-hare-build")) : Jobs.builds

    function clock(s) {
        const m = Math.floor(s / 60), two = n => String(n).padStart(2, "0")
        return m < 60 ? m + ":" + two(Math.floor(s % 60)) : Math.floor(m / 60) + ":" + two(m % 60) + ":" + two(Math.floor(s % 60))
    }
    // ---- the job: the one that has run longest, one of the shell's own or a build in a terminal
    property var job: null                     // { key, id, label, started, ended, code, folder }
    function choose() {
        now = Date.now()
        if (job && job.ended) { if (now - job.ended > 120000) job = null; return }
        const all = Jobs.jobs.filter(j => j.running).map(j => ({ key: "own:" + j.id, id: j.id, label: String(j.label || j.cmd), started: j.started, ended: 0, code: 0, folder: "" }))
            .concat(builds.map(b => ({ key: b.key, id: 0, label: b.name, started: b.started, ended: 0, code: 0, folder: b.folder })))
            .filter(j => now - j.started >= soon * 1000).sort((a, b) => a.started - b.started)
        if (job && all.some(j => j.key === job.key)) return
        if (job && job.id === 0) { finish(0); return }          // a build ended; how, nobody outside its terminal knows
        const mine = job ? Jobs.byId(job.id) : null
        if (mine && mine.code !== 130) { finish(mine.code); return }                       // 130: you stopped it
        job = all[0] || null
    }
    function finish(code) { job = Object.assign({}, job, { ended: Date.now(), code: code, label: job.label.length > 18 ? job.label.slice(0, 17) + "…" : job.label }) }
    Connections {
        target: Jobs
        function onChanged() { if (root.job && !root.job.ended) root.choose() }
    }
    onBuildsChanged: choose()
    Timer { interval: Math.min(5000, root.soon * 500); repeat: true; triggeredOnStart: true; onTriggered: root.choose()
            running: Jobs.runningCount > 0 || root.builds.length > 0 || root.job !== null }
    Binding { target: Jobs; property: "awaited"; value: root.job !== null && !root.job.ended }
    Component.onDestruction: Jobs.awaited = false

    // ---- the download: the first one under way, once it has gone on for three seconds
    property var fish: null                    // { id, pct, over, file }
    readonly property var loading: Downloads.jobs.find(j => Downloads.isActive(j)) || null
    readonly property bool wet: loading !== null
    Timer { interval: 3000; running: root.wet && !root.fish; onTriggered: if (root.loading) root.fish = { id: root.loading.id, pct: root.loading.pct, over: false, file: "" } }
    Timer { interval: 120000; running: !!root.fish && root.fish.over; onTriggered: root.fish = null }
    Connections {
        target: Downloads
        function onJobsChanged() {
            const f = root.fish
            if (!f || f.over) return
            const j = Downloads.jobs.find(x => x.id === f.id)
            if (j && j.status === "done") root.fish = { id: f.id, pct: 1, over: true, file: String(j.file || "") }
            else if (!j || !Downloads.pending(j)) root.fish = null                                    // it got away
            else if (j.pct !== f.pct) root.fish = { id: f.id, pct: j.pct, over: false, file: "" }
        }
    }

    function open() {
        if (kind === "rod") {
            if (over && fish.file.startsWith("/")) Icons.openFolder(fish.file, true)
            else Panels.bring("dl")
            if (over) fish = null
        } else if (kind === "kettle") {
            if (job.id > 0) { Jobs.selectedId = job.id; Ui.openJobs() }
            else if (over && job.folder.startsWith("/")) Icons.openFolder(job.folder)
            else Ui.openJobs()
            if (over) job = null
        }
    }

    // ---- the drawing, one letter for each of the rabbit's pixels
    readonly property var ink: ({ a: "#f3e9d2", b: "#4d5f73", c: "#7f9bb3", d: "#f2b01e", e: "#c8553d", f: "#6d4c36", g: "#b9b0a2", r: "#8a5f3f" })
    readonly property var pot: ["......a......", "....bbbbb....", "...ccccccc.b.", ".b.cccccccbb.", ".bbccccccccb.", "..bcccccccc..", "...bbbbbbb..."]
    readonly property var small: ["......d......", ".....dded....", "....ddeedd...", "....deeeed...", "...fffffff...", "....f.f.f...."]
    readonly property var tall: ["......d.......", ".d...dded..d..", "ded.ddeeddded.", "ded.deeeedded.", "...fffffff....", "....f.f.f....."]
    readonly property var embers: [".....e.e.....", "...fffffff...", "....f.f.f...."]
    readonly property var steam: ["....a........", ".....a..a....", "....a..a.....", "...a....a....", "....a..a....."]
    readonly property var shell: ["...aa...", "..aaea..", ".aaeeaa.", ".aeaaea.", "..aaaa.."]
    property int beat: 0
    Timer { interval: 420; repeat: true; running: root.visible && root.working && !root.still && root.kind === "kettle"; onTriggered: root.beat++ }
    onBeatChanged: art.requestPaint()
    onKindChanged: art.requestPaint()
    onOverChanged: art.requestPaint()
    onBigChanged: art.requestPaint()
    onHookChanged: art.requestPaint()
    onWorkingChanged: art.requestPaint()
    onMirroredChanged: art.requestPaint()
    Canvas {
        id: art
        anchors.fill: parent
        antialiasing: false
        smooth: false
        onPaint: {
            const c = getContext("2d")
            c.reset()
            c.clearRect(0, 0, width, height)
            if (!root.working || root.kind === "") return
            const feet = height - (root.kind === "rod" ? root.under : 0)
            c.translate(root.mirrored ? 44 * root.pixel : root.cells * root.pixel, feet)      // the rabbit's own left edge, at its feet
            c.scale(root.mirrored ? -root.pixel : root.pixel, root.pixel)
            const dot = (x, y, w, h, col) => { c.fillStyle = col; c.fillRect(x, y, w, h) }
            const draw = (rows, x, y, flip) => rows.forEach((row, j) => { for (let i = 0; i < row.length; i++) { const k = row[flip ? row.length - 1 - i : i]; if (k !== ".") dot(x + i, y + j, 1, 1, root.ink[k]) } })
            if (root.kind === "kettle") {
                const turn = root.beat % 2 === 1
                if (root.over) {
                    draw(root.pot, -20, -12)
                    draw(root.embers, -20, -3)
                    if (root.good) draw(root.steam, -20, -19, turn)
                } else {
                    draw(root.pot, -20, -13)
                    if (root.big) draw(root.tall, -20, -6)
                    else draw(root.small, -20, -6)
                    if (turn) { dot(-14, -7, 1, 1, root.ink.d); dot(-15, -4, 1, 1, root.ink.d) }
                }
                return
            }
            const deep = root.shaft + 1
            dot(-root.cells, 0, root.cells + 44, deep, "#1b1a17")
            dot(-root.cells, 0, root.cells + 44, 1, "#5a554d")
            dot(-24, 0, 15, deep, "#030303")
            for (let i = 0; i < 4; i++) { dot(-24 + i * 4, 7, 2, 1, root.ink.b); if (i < 3) dot(-22 + i * 4, 8, 2, 1, root.ink.b) }
            for (let i = 0; i <= 28; i++) dot(-16 + i, -27 + Math.round(i * 21 / 28), 1, 1, root.ink.r)
            const end = root.over ? -18 : root.hook
            c.fillStyle = root.ink.g
            c.fillRect(-16, -26, 0.5, end + 26)
            if (root.over) draw(root.shell, -20, end)
            else {
                dot(-17, end, 1, 1, root.ink.e); dot(-17, end + 1, 2, 1, root.ink.e); dot(-16, end + 2, 1, 1, root.ink.a)
                if (root.fish.pct >= 0.15) draw(root.shell, -20, end + 3)
            }
        }
    }
    Rectangle {
        visible: root.working && root.label !== ""
        width: Math.min(root.width, says.implicitWidth + 12)
        height: says.implicitHeight + 4
        x: root.mirrored ? root.width - width : 0
        radius: 3
        color: "#d90d0d0d"
        Txt { id: says; anchors.centerIn: parent; width: Math.min(implicitWidth, root.width - 12); elide: Text.ElideRight; text: root.label; color: "#f3e9d2"; font.pixelSize: Theme.fontSmall }
    }
}
