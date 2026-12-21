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
    // plays. The applications offered are the ones WirePlumber has seen play (its stream-properties, read only: it writes
    // that file itself) and the ones given a volume here.
    function appKey(n) {
        const p = (n && n.properties) || {}
        return String(p["application.name"] || p["application.id"] || "")
    }
    function appLabel(key) {
        const m = /^PipeWire ALSA \[(.+)\]$/.exec(key)
        return m ? m[1] : key
    }
    readonly property var playingKeys: streams.map(n => appKey(n)).filter(k => k !== "")
    property var wpVolumes: ({})                 // WirePlumber's remembered volume of each application (0..1, as shown)
    readonly property var knownApps: {
        const all = Object.assign({}, wpVolumes, Config.audioAppVolumes || {})
        return Object.keys(all).filter(k => playingKeys.indexOf(k) < 0)
            .sort((a, b) => appLabel(a).toLowerCase().localeCompare(appLabel(b).toLowerCase()))
    }
    function appVolume(key) {
        const own = appliedVolume(key)
        if (typeof own === "number") return own
        const wp = wpVolumes[key]
        return typeof wp === "number" ? wp : 1
    }
    function setAppVolume(key, v) {
        v = Math.max(0, Math.min(1.0, v))
        for (const n of streams) if (appKey(n) === key && n.audio) { n.audio.muted = false; n.audio.volume = v }
        remember(key, v)
    }
    // the slider moves many times a second: the setting is written once it rests
    property var pendingVolumes: ({})
    function remember(key, v) {
        const p = Object.assign({}, pendingVolumes)
        p[key] = Math.round(Math.max(0, Math.min(1.0, v)) * 100) / 100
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
        const p = pendingVolumes[key]
        return typeof p === "number" ? p : (Config.audioAppVolumes || {})[key]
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
    // read again when the Sound page or the AUDIO popup shows: the file may have come or changed since
    function refreshWp() { wpState.reload() }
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
        wpVolumes = out
    }
    function setDefaultSink(n) { Pipewire.preferredDefaultAudioSink = n }
    function setDefaultSource(n) { Pipewire.preferredDefaultAudioSource = n }
}
