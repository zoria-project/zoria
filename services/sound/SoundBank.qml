// SoundBank.qml — what plays services/Sounds.qml's sounds: a QtMultimedia SoundEffect for each, two for the keys so a fast
// typist's clacks overlap instead of cutting each other short. Sounds.qml loads it by URL; without qt6-multimedia it does not
// compile, and the shell carries on silent.
import QtQuick
import QtMultimedia

Item {
    id: bank
    property string folder: ""
    readonly property var names: ["key1", "key2", "key3", "key4", "space", "enter", "back", "open", "close", "notify", "alert",
                                  "workspace", "shutter", "toggle-on", "toggle-off"]
    property var effects: ({})
    property var turn: ({})

    Component { id: effect; SoundEffect {} }
    Component.onCompleted: {
        const made = {}
        for (const n of names) {
            made[n] = []
            for (let i = 0; i < (/^key|^space$|^back$/.test(n) ? 2 : 1); i++)
                made[n].push(effect.createObject(bank, { source: "file://" + folder + "/" + n + ".wav" }))
        }
        effects = made
    }
    // volume 0..1 as the slider shows it; squared, so its middle sounds like the middle
    function play(name, volume) {
        const copies = effects[name]
        if (!copies || copies.length === 0) return
        const i = (turn[name] || 0) % copies.length
        turn[name] = i + 1
        copies[i].volume = Math.max(0, Math.min(1, volume)) * Math.max(0, Math.min(1, volume))
        copies[i].play()
    }
}
