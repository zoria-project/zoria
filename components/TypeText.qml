// TypeText.qml — text that types itself out, character by character, with a block cursor.
// Set `content` (not `text`). Retypes whenever the content changes or `replay()` is called.
import QtQuick
import qs.config

Txt {
    id: root
    property string content: ""
    property int speed: Config.typewriterSpeed
    property int shown: Config.typewriter ? 0 : content.length
    readonly property bool typing: shown < content.length

    text: content.slice(0, shown) + (typing ? "█" : "")

    function replay() {
        if (!Config.typewriter) { shown = content.length; return }
        shown = 0
        tick.restart()
    }
    onContentChanged: {
        // keep a common prefix: "SYSADMIN // DISKS" -> "SYSADMIN // LOGS" only retypes the tail
        let i = 0
        const prev = text.replace("█", "")
        while (i < prev.length && i < content.length && prev[i] === content[i]) i++
        shown = Config.typewriter ? Math.min(i, shown) : content.length
        if (Config.typewriter) tick.restart()
    }
    onVisibleChanged: if (visible) replay()

    Timer {
        id: tick
        interval: root.speed
        repeat: true
        onTriggered: {
            // speed up on long strings so nothing takes more than ~0.6 s
            const step = Math.max(1, Math.ceil(root.content.length / 45))
            root.shown = Math.min(root.content.length, root.shown + step)
            if (root.shown >= root.content.length) stop()
        }
    }
}
