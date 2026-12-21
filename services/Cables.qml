// Cables.qml — the patchbay's cables (PRESETS D58): when this happens, do that. Boxes on the left are events, boxes on
// the right are actions, a cable joins two. Kept in ~/.config/zoria/cables.json, so they are there after a restart; the
// work is WIRES' (tools/fs/wires.hpp): every plugged-in cable is one rule in the ZORIAFS daemon, which hears the events
// and answers with the action and the cable it came through. A command stays here: its rule only says "this cable's".
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    property var from: []          // [{ id, kind, value }]
    property var to: []
    property var cables: []        // [{ id, from, to, off }]
    property string problem: ""    // why the last change was not taken
    property var last: null        // { id, at }: the cable something last went through
    signal fired(string id)

    // ------------------------------------------------------------------ what there is to plug in
    // choices: [[value, words]]; words come after the box's title. free: any text, with what to write there.
    readonly property var panelChoices: Panels.all.filter(p => !Panels.off(p.key)).map(p => p.key)
    readonly property var events: [
        { kind: "workspace", title: "Workspace", first: "2", choices: [1, 2, 3, 4, 5, 6, 7, 8, 9].map(n => [String(n), "becomes " + n]) },
        { kind: "app", title: "Window", first: "firefox", choices: openApps().map(a => [a, a + " in front"]), free: "an application, e.g. firefox" },
        { kind: "panel", title: "Panel", first: "strata open", choices: panelPairs("opens", "closes") },
        { kind: "preset", title: "Preset", first: "GHOST", choices: Settings.presets.map(p => [p.name, "becomes " + p.name]) },
        { kind: "job", title: "Job", first: "done", choices: [["done", "is done"], ["failed", "fails"]] },
        { kind: "build", title: "Build", first: "ended", choices: [["ended", "ends"]] },
        { kind: "download", title: "Download", first: "done", choices: [["done", "is done"], ["failed", "fails"]] },
        { kind: "shot", title: "Screenshot", first: "text", choices: [["text", "has text"]] },
        { kind: "timer", title: "Timer", first: "done", choices: [["done", "rings"]] },
        { kind: "tasks", title: "Tasks", first: "0", choices: [["0", "are all done"]] },
        { kind: "audio", title: "Sound", first: "muted", choices: [["muted", "is muted"], ["unmuted", "comes back"]] }
    ]
    readonly property var actions: [
        { kind: "panel", title: "Panel", first: "notes open", choices: panelPairs("open", "close") },
        { kind: "media", title: "Player", first: "pause", choices: [["pause", "pause"], ["play", "play"], ["next", "next"]] },
        { kind: "audio", title: "Sound", first: "mute", choices: [["mute", "mute"], ["unmute", "unmute"], ["volume 30", "volume 30"], ["volume 60", "volume 60"], ["volume 100", "volume 100"]] },
        { kind: "notify", title: "Notice", first: "It is done", choices: [], free: "title | text" },
        { kind: "nox", title: "NOX", first: "What changed on my desktop?", choices: [], free: "a question for NOX" },
        { kind: "run", title: "Command", first: "", choices: [], free: "a command, run as a job" },
        { kind: "workspace", title: "Workspace", first: "1", choices: [1, 2, 3, 4, 5, 6, 7, 8, 9].map(n => [String(n), "go to " + n]) },
        { kind: "preset", title: "Preset", first: "GHOST", choices: Settings.presets.map(p => [p.name, "put on " + p.name]) },
        { kind: "lock", title: "Screen", first: "lock", choices: [["lock", "lock"]] }
    ]
    function panelPairs(opens, closes) {
        const out = []
        for (const k of panelChoices) out.push([k + " open", opens], [k + " closed", closes])
        return out
    }
    function openApps() {
        const seen = []
        for (const w of Windows.rawWindows) if (w.cls && seen.indexOf(w.cls) < 0) seen.push(w.cls)
        return seen.sort()
    }
    function kindOf(side, kind) { return (side === "from" ? events : actions).find(k => k.kind === kind) || null }
    function box(side, id) { return root[side].find(b => b.id === id) || null }
    // the two lines on a box
    function titleOf(side, b) {
        if (b.kind === "panel") return Panels.label(b.value.split(" ")[0])
        const k = kindOf(side, b.kind)
        return k ? k.title : b.kind
    }
    function wordsOf(side, b) {
        const k = kindOf(side, b.kind)
        if (b.kind === "app") return b.value === "" ? "which one?" : b.value + " in front"
        const c = k ? k.choices.find(x => x[0] === b.value) : null
        return c ? c[1] : b.value !== "" ? b.value : k && k.free ? k.free : ""
    }

    // ------------------------------------------------------------------ as WIRES says it
    function on(b) {
        if (b.kind === "app") return { topic: "focus", key: b.value }
        if (b.kind === "panel") return { topic: "panel", key: b.value.split(" ")[0], value: b.value.split(" ")[1] }
        return { topic: b.kind, value: b.value }
    }
    function act(b) {
        const v = b.value
        switch (b.kind) {
        case "panel": return { path: "panels/" + v.split(" ")[0] + "/ctl", value: v.split(" ")[1] === "open" ? "open" : "close" }
        case "media": case "audio": return { path: b.kind + "/ctl", value: v }
        case "notify": return { path: "ctl", value: "notify " + v }
        case "preset": return { path: "ctl", value: "preset " + v }
        case "lock": return { path: "ctl", value: "lock" }
        case "nox": return { path: "nox/ask", value: v }
        case "run": return { path: "jobs/run", value: "cable" }
        }
        return { path: b.kind, value: v }
    }
    function ruleText(c) {
        const f = box("from", c.from), t = box("to", c.to)
        if (!f || !t) return ""
        const o = on(f), a = act(t)
        return (o.topic + (o.key ? " " + o.key : "") + (o.value ? " = " + o.value : "")) + "  →  " + (t.kind === "run" ? "$ " + t.value : a.path + " " + a.value)
    }
    function rules() {
        const out = []
        for (const c of cables) {
            const f = box("from", c.from), t = box("to", c.to)
            if (c.off || !f || !t || f.value.trim() === "" || t.value.trim() === "") continue
            out.push({ id: c.id, on: on(f), action: act(t) })
        }
        return out
    }

    // ------------------------------------------------------------------ changing them
    property int next: 1
    function newId(letter) { return letter + next++ }
    function add(side, kind, value) {
        const k = kindOf(side, kind)
        if (!k || root[side].length >= 24) return ""
        const b = { id: newId(side === "from" ? "f" : "t"), kind: kind, value: value !== undefined ? value : k.first }
        root[side] = root[side].concat([b])
        settle()
        return b.id
    }
    function set(side, id, value) {
        root[side] = root[side].map(b => b.id === id ? { id: b.id, kind: b.kind, value: String(value).replace(/[\r\n]+/g, " ").slice(0, 500) } : b)
        settle()
    }
    function remove(side, id) {
        cables = cables.filter(c => c[side] !== id)
        root[side] = root[side].filter(b => b.id !== id)
        settle()
    }
    function plug(fromId, toId) {
        const have = cables.find(c => c.from === fromId && c.to === toId)
        if (have) return have.id
        if (!box("from", fromId) || !box("to", toId) || cables.length >= 64) return ""
        const c = { id: newId("c"), from: fromId, to: toId, off: false }
        cables = cables.concat([c])
        settle()
        return c.id
    }
    function unplug(id) { cables = cables.filter(c => c.id !== id); settle() }
    function pause(id, off) { cables = cables.map(c => c.id === id ? { id: c.id, from: c.from, to: c.to, off: off } : c); settle() }
    function test(id) { ZoriaFs.tell({ cmd: "cable_test", id: id }) }

    // ------------------------------------------------------------------ to the daemon, and into the file
    // The daemon refuses rules that go round in a circle. A change is written down when it was taken; one that was not
    // is taken back, and `problem` says why. Without ZORIAFS a change is only written down.
    property string good: ""       // the last state that was taken
    property string asked: ""      // the one the daemon is looking at
    function state() { return JSON.stringify({ version: 1, next: next, from: from, to: to, cables: cables }) }
    function put(text) {
        const s = JSON.parse(text), known = b => b && typeof b.id === "string" && typeof b.kind === "string" && typeof b.value === "string"
        from = (s.from || []).filter(b => known(b) && kindOf("from", b.kind))
        to = (s.to || []).filter(b => known(b) && kindOf("to", b.kind))
        cables = (s.cables || []).filter(c => c && /^c\d+$/.test(c.id) && box("from", c.from) && box("to", c.to))
        next = Math.max(1, Number(s.next) || 1, ...from.concat(to, cables).map(x => (Number(String(x.id).slice(1)) || 0) + 1))
    }
    function settle() {
        problem = ""
        if (!ZoriaFs.mounted) { keep(state()); return }
        send()
    }
    function send() {
        asked = state()
        ZoriaFs.tell({ cmd: "cables", rules: rules() })
    }
    function answered(ok, why) {
        if (asked === "") return
        const was = asked
        asked = ""
        if (ok) { keep(was); return }
        if (state() !== was) { send(); return }            // changed again since: the newer one is asked about
        problem = /cycle/.test(why) ? "That would go round in a circle, so it was not plugged in" : why
        if (good !== "" && good !== was) { put(good); send() }
    }
    function keep(text) {
        if (text === good) return
        good = text
        file.setText(JSON.stringify(JSON.parse(text), null, 1) + "\n")
    }

    // ------------------------------------------------------------------ what comes through
    function arrived(id) { last = { id: id, at: Date.now() }; fired(id) }
    function runCommand(id) {
        const c = cables.find(x => x.id === id), b = c ? box("to", c.to) : null
        if (!b || b.kind !== "run" || b.value.trim() === "") return "no command for " + id
        const job = Jobs.run(b.value, "cable", true)
        if (job) job.cable = true                      // its end is no event: a command cannot start itself again
        return ""
    }
    // Moments the desktop's state does not show. Only told when a cable listens.
    function listening(kind) { return cables.some(c => !c.off && (box("from", c.from) || {}).kind === kind) }
    function happened(topic, value) { if (listening(topic)) ZoriaFs.tell({ cmd: "happened", topic: topic, value: value }) }
    readonly property bool hearsBuilds: listening("build")
    Connections {
        target: Jobs
        function onFinished(job) { if (!job.cable) root.happened("job", job.code === 0 ? "done" : "failed") }
        function onBuildEnded() { root.happened("build", "ended") }
    }
    Binding { target: Jobs; property: "hearing"; value: root.hearsBuilds }
    Connections { target: Downloads; function onEnded(status) { root.happened("download", status) } }
    Connections { target: ShotText; function onFound() { root.happened("shot", "text") } }
    Connections { target: ZoriaFs; function onMountedChanged() { if (ZoriaFs.mounted) root.send() } }

    readonly property string path: (Quickshell.env("XDG_CONFIG_HOME") || (Quickshell.env("HOME") + "/.config")) + "/zoria/cables.json"
    FileView { id: file; path: root.path; blockLoading: true; printErrors: false }
    FileView { id: spoilt; path: root.path + ".broken"; printErrors: false }
    // the first look: boxes to start from, nothing plugged in
    readonly property var starter: ({ version: 1, next: 11, cables: [],
        from: [["f1", "workspace", "2"], ["f2", "panel", "strata open"], ["f3", "build", "ended"], ["f4", "shot", "text"], ["f5", "app", "firefox"]].map(b => ({ id: b[0], kind: b[1], value: b[2] })),
        to: [["t6", "panel", "notes open"], ["t7", "media", "pause"], ["t8", "notify", "It is done"], ["t9", "nox", "What changed on my desktop?"], ["t10", "preset", "GHOST"]].map(b => ({ id: b[0], kind: b[1], value: b[2] })) })
    Component.onCompleted: {
        const text = String(file.text() || "")
        try { put(text.trim() !== "" ? text : JSON.stringify(starter)) }
        catch (e) { spoilt.setText(text); put(JSON.stringify(starter)); problem = "cables.json could not be read; it was kept as cables.json.broken" }
        good = state()
        if (ZoriaFs.mounted) send()
    }
}
