// TypeText.qml — a header that appears on its own. Two ways, both in Settings → Effects:
//   typewriter (Config.typewriter)  character by character, with a block cursor;
//   decrypt (Config.decrypt)        the user's pick "B, cracking the cipher" (PRESETS D41): every letter starts as a
//                                   scrambled glyph and they land in a random order, each one flashing the accent as it
//                                   lands; on in GHOST and its sub-presets. Decrypt wins when both are on.
// Set `content` (not `text`). It plays again when the content changes (a common prefix stays put) or `replay()` is called.
import QtQuick
import qs.config

Txt {
    id: root
    property string content: ""
    readonly property bool decrypting: Config.decrypt
    readonly property bool animated: Config.decrypt || Config.typewriter
    property int speed: decrypting ? Config.decryptSpeed : Config.typewriterSpeed

    // typewriter: how many characters are out
    property int shown: animated ? 0 : content.length
    // decrypt: the order the letters land in (indices of the content, spaces left out), how many have landed, when each
    // landed (for its flash), and a frame count that scrambles the rest again on every tick
    property var order: []
    property int landedCount: 0
    property var landedAt: ({})
    property int frame: 0
    readonly property int flashMs: 180
    readonly property string glyphs: "ABCDEFGHJKLMNPQRSTUVWXYZ0123456789#$%&*+=<>/\\|?"

    readonly property bool typing: decrypting ? landedCount < order.length : shown < content.length
    textFormat: decrypting ? Text.StyledText : Text.PlainText
    text: decrypting ? scrambled(frame) : content.slice(0, shown) + (typing ? "█" : "")

    function esc(c) { return c === "&" ? "&amp;" : c === "<" ? "&lt;" : c === ">" ? "&gt;" : c }
    function hex(c) { return "#" + [c.r, c.g, c.b].map(v => ("0" + Math.round(v * 255).toString(16)).slice(-2)).join("") }
    function scrambled(_frame) {
        if (!typing && !tick.running) return content.split("").map(esc).join("")
        const now = Date.now()
        let out = ""
        for (let i = 0; i < content.length; i++) {
            const c = content[i]
            if (c === " ") { out += " "; continue }
            const t = landedAt[i]
            if (t === undefined) out += "<font color=\"" + hex(Theme.fgFaint) + "\">" + esc(glyphs[Math.floor(Math.random() * glyphs.length)]) + "</font>"
            else if (now - t < flashMs) out += "<font color=\"" + hex(Theme.accent) + "\">" + esc(c) + "</font>"
            else out += esc(c)
        }
        return out
    }
    // the letters after `keep` land again, in a new random order
    function scramble(keep) {
        const idx = []
        for (let i = keep; i < content.length; i++) if (content[i] !== " ") idx.push(i)
        for (let i = idx.length - 1; i > 0; i--) { const j = Math.floor(Math.random() * (i + 1)); const x = idx[i]; idx[i] = idx[j]; idx[j] = x }
        const at = {}
        for (let i = 0; i < keep; i++) at[i] = 0                         // the kept prefix: landed long ago, no flash
        order = idx
        landedAt = at
        landedCount = 0
    }

    function replay() {
        if (!animated) { shown = content.length; return }
        shown = 0
        if (decrypting) scramble(0)
        tick.restart()
    }
    onContentChanged: {
        // keep a common prefix: "SYSADMIN // DISKS" -> "SYSADMIN // LOGS" only plays the tail
        let i = 0
        const prev = decrypting ? lastContent : text.replace("█", "")
        while (i < prev.length && i < content.length && prev[i] === content[i]) i++
        lastContent = content
        if (decrypting) { scramble(i); tick.restart(); return }
        shown = Config.typewriter ? Math.min(i, shown) : content.length
        if (Config.typewriter) tick.restart()
    }
    property string lastContent: ""
    onVisibleChanged: if (visible) replay()

    Timer {
        id: tick
        interval: root.speed
        repeat: true
        onTriggered: {
            // speed up on long strings so nothing takes much more than half a second
            if (root.decrypting) {
                const now = Date.now()
                const step = Math.max(1, Math.ceil(root.order.length / 30))
                const at = Object.assign({}, root.landedAt)
                for (let k = 0; k < step && root.landedCount < root.order.length; k++) at[root.order[root.landedCount++]] = now
                root.landedAt = at
                root.frame++
                // done once every letter has landed and the last flash has faded
                if (root.landedCount >= root.order.length && now - Math.max(0, ...Object.values(at)) >= root.flashMs) { stop(); root.frame++ }
                return
            }
            const step = Math.max(1, Math.ceil(root.content.length / 45))
            root.shown = Math.min(root.content.length, root.shown + step)
            if (root.shown >= root.content.length) stop()
        }
    }
}
