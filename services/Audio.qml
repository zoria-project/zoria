// Audio.qml — Pipewire: default output/input, device selection, per-app streams.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Services.Pipewire
import qs.config

Singleton {
    id: root

    readonly property var sink: Pipewire.defaultAudioSink
    readonly property var source: Pipewire.defaultAudioSource
    readonly property bool ready: !!sink && !!sink.audio
    readonly property real volume: ready ? sink.audio.volume : 0
    readonly property bool muted: ready ? sink.audio.muted : false
    readonly property bool micReady: !!source && !!source.audio
    readonly property real micVolume: micReady ? source.audio.volume : 0
    readonly property bool micMuted: micReady ? source.audio.muted : false

    readonly property var nodes: (Pipewire.nodes.values || []).filter(n => !!n.audio)
    readonly property var sinks: nodes.filter(n => n.isSink && !n.isStream)
    readonly property var sources: nodes.filter(n => !n.isSink && !n.isStream)
    readonly property var streams: nodes.filter(n => n.isStream && mediaClass(n) === "Stream/Output/Audio")

    // PwObjectTracker keeps node properties live
    PwObjectTracker { objects: root.nodes }

    function mediaClass(n) { return n.properties ? (n.properties["media.class"] || "") : "" }
    function label(n) {
        if (!n) return ""
        if (n.isStream) {
            const p = n.properties || {}
            return (p["application.name"] || n.description || n.name) + (p["media.name"] ? " — " + p["media.name"] : "")
        }
        return n.description || n.nickname || n.name
    }

    function setVolume(v) {
        if (!ready) return
        sink.audio.muted = false
        sink.audio.volume = Math.max(0, Math.min(1.0, v))
    }
    function step(delta) { setVolume(volume + delta) }
    function toggleMute() { if (ready) sink.audio.muted = !sink.audio.muted }
    function toggleMic() { if (micReady) source.audio.muted = !source.audio.muted }
    function setMicVolume(v) { if (micReady) source.audio.volume = Math.max(0, Math.min(1.0, v)) }
    function setNodeVolume(n, v) {
        if (!n || !n.audio) return
        n.audio.muted = false
        n.audio.volume = Math.max(0, Math.min(1.0, v))
        if (n.isStream && appKey(n) !== "") remember(appKey(n), v)
    }

    // ---- the volume of an application that is not playing. PipeWire has no sound of it to turn down, so the shell keeps
    // the volume (Config.audioAppVolumes, by application.name or .id) and puts it on the application's sound the moment it
    // plays. Only applications running now are offered: the ones connected to the sound server, and the ones WirePlumber has
    // seen play (its stream-properties, read only: it writes that file itself) that have a process. One application may
    // have several names there ("VRising", "VRising.exe"): they are one row and one volume, by appId().
    function appKey(n) {
        const p = (n && n.properties) || {}
        return String(p["application.name"] || p["application.id"] || "")
    }
    function appLabel(key) {
        const m = /^PipeWire ALSA \[(.+)\]$/.exec(key)
        return m ? m[1] : key
    }
    // the same letters with and without .exe are one application, but for a name any program could have: a "Game.exe" is
    // not the "game" beside it
    function appId(key) {
        const name = appLabel(String(key || "")).toLowerCase(), bare = name.replace(/\.exe$/, "")
        return ["game", "launcher", "client", "main", "start", "player", "app"].indexOf(bare) >= 0 ? name : bare
    }
    // the desktop's own voices: always there, and nothing anyone turns down as an application
    readonly property var notApps: ["", "kded6", "libcanberra", "org.freedesktop.libcanberra", "quickshell", "plasmashell", "pipewire", "wireplumber"]
    readonly property var playingIds: streams.map(n => appId(appKey(n))).filter(k => k !== "")
    property var processes: []                   // the names of your processes, lower case
    property var clients: []                     // application.name of what is connected to the sound server
    property var clientProcs: []                 // the process names of those: "D2R.exe" is no second row beside "Diablo II: Resurrected"
    function runs(key) {
        for (const id of [appId(key), appLabel(key).toLowerCase()])
            if (processes.indexOf(id) >= 0 || (id.length > 15 && processes.indexOf(id.slice(0, 15)) >= 0)) return true
        return appId(appId(key) + ".exe") === appId(key) && processes.indexOf(appId(key) + ".exe") >= 0
    }
    property var wpVolumes: ({})                 // WirePlumber's remembered volume of each application (0..1, as shown)
    readonly property var knownApps: {
        const out = [], ids = playingIds.concat(notApps)
        for (const k of clients.concat(Object.keys(wpVolumes).filter(k => runs(k)))) {
            if (ids.indexOf(appId(k)) >= 0) continue
            if (clients.indexOf(k) < 0 && clientProcs.some(c => c === appLabel(k).toLowerCase().slice(0, 15))) continue
            ids.push(appId(k))
            out.push(k)
        }
        return out.sort((a, b) => appLabel(a).toLowerCase().localeCompare(appLabel(b).toLowerCase()))
    }
    function appVolume(key) {
        const own = appliedVolume(key)
        if (typeof own === "number") return own
        const wp = wpVolumes[key]
        return typeof wp === "number" ? wp : 1
    }
    function setAppVolume(key, v) {
        v = Math.max(0, Math.min(1.0, v))
        for (const n of streams) if (appId(appKey(n)) === appId(key) && n.audio) { n.audio.muted = false; n.audio.volume = v }
        remember(key, v)
    }
    // the slider moves many times a second: the setting is written once it rests
    property var pendingVolumes: ({})
    function remember(key, v) {
        const p = Object.assign({}, pendingVolumes)
        p[appId(key)] = Math.round(Math.max(0, Math.min(1.0, v)) * 100) / 100
        pendingVolumes = p
        saveTimer.restart()
    }
    Timer {
        id: saveTimer
        interval: 400
        onTriggered: {
            const m = Object.assign({}, Config.audioAppVolumes || {}, root.pendingVolumes)
            root.pendingVolumes = ({})
            Settings.setConfig("audioAppVolumes", m)
        }
    }
    function appliedVolume(key) {
        const p = pendingVolumes[appId(key)]
        return typeof p === "number" ? p : (Config.audioAppVolumes || {})[appId(key)]
    }
    // a sound that starts playing gets its application's volume, once (after WirePlumber put back its own)
    property var seenStreams: ({})
    onStreamsChanged: applyTimer.restart()
    Timer {
        id: applyTimer
        interval: 300
        onTriggered: {
            const seen = ({})
            for (const n of root.streams) {
                const id = String(n.id)
                seen[id] = true
                if (root.seenStreams[id] || !n.audio) continue
                const v = root.appliedVolume(root.appKey(n))
                if (typeof v === "number" && Math.abs(n.audio.volume - v) > 0.004) n.audio.volume = v
            }
            root.seenStreams = seen
        }
    }
    FileView {
        id: wpState
        // WirePlumber's own state folder: the session's base one (the shell's XDG_STATE_HOME may be a ZORIA profile's)
        path: (Quickshell.env("ZORIA_BASE_STATE_HOME") || Quickshell.env("XDG_STATE_HOME") || Quickshell.env("HOME") + "/.local/state") + "/wireplumber/stream-properties"
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: root.readWp(text())
        onLoadFailed: root.wpVolumes = ({})
    }
    // read again when the Sound page or the AUDIO popup shows, and every few seconds while it does
    function refreshApps() {
        wpState.reload()
        if (!appsProc.running) appsProc.running = true
    }
    Process {
        id: appsProc
        command: ["sh", Quickshell.shellPath("scripts/audio-apps.sh")]
        stdout: StdioCollector { onStreamFinished: root.readApps(text) }
    }
    function readApps(t) {
        const cut = t.indexOf("\nC\n")
        const names = ({}), byPid = ({})
        for (const l of t.slice(0, Math.max(0, cut)).split("\n")) {
            const m = /^P (\d+) (.+)$/.exec(l)
            if (!m) continue
            const name = m[2].trim().toLowerCase()
            names[name] = true
            byPid[m[1]] = (byPid[m[1]] || []).concat(name)
        }
        const procs = Object.keys(names).sort()
        let list = [], own = []
        // only what comes through the PulseAudio side is an application; the native clients are PipeWire's own and portals
        try {
            const from = JSON.parse(t.slice(cut + 3)).map(o => (o.info && o.info.props) || {})
                .filter(p => p["client.api"] === "pipewire-pulse" && String(p["application.name"] || "") !== "")
            list = from.map(p => String(p["application.name"]))
            for (const p of from) own = own.concat(byPid[String(p["application.process.id"])] || [])
        } catch (e) {}
        // the same as before: leave the rows alone, a slider may be under the pointer
        if (JSON.stringify(procs) !== JSON.stringify(processes)) processes = procs
        if (JSON.stringify(own) !== JSON.stringify(clientProcs)) clientProcs = own
        if (JSON.stringify(list) !== JSON.stringify(clients)) clients = list
    }
    function readWp(t) {
        const out = ({})
        for (const line of String(t || "").split("\n")) {
            const m = /^Output\/Audio:application\.(?:name|id):(.*?)=(\{.*\})\s*$/.exec(line)
            if (!m) continue
            const key = m[1].replace(/\\(.)/g, (s, c) => ({ s: " ", o: "[", c: "]", e: "=" })[c] || c)
            let v = 1
            try { const j = JSON.parse(m[2]); if (typeof j.volume === "number") v = Math.cbrt(j.volume) } catch (e) {}
            out[key] = Math.round(v * 100) / 100
        }
        if (JSON.stringify(out) !== JSON.stringify(wpVolumes)) wpVolumes = out
    }
    function setDefaultSink(n) { Pipewire.preferredDefaultAudioSink = n }
    function setDefaultSource(n) { Pipewire.preferredDefaultAudioSource = n }
}
