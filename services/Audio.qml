// Audio.qml — Pipewire: default output/input, device selection, per-app streams.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Services.Pipewire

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
    function setNodeVolume(n, v) { if (n && n.audio) { n.audio.muted = false; n.audio.volume = Math.max(0, Math.min(1.0, v)) } }
    function setDefaultSink(n) { Pipewire.preferredDefaultAudioSink = n }
    function setDefaultSource(n) { Pipewire.preferredDefaultAudioSource = n }
}
