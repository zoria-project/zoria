// ShotText.qml — the text in your screenshots, read as they are made (scripts/ocr.sh --file, tesseract). A screenshot's
// notice gets COPY TEXT when there is any (NotificationCard.qml). On this machine only, kept in memory until the shell
// ends, never written down; one picture at a time, at the lowest priority. Off: Config.screenshotText. Without tesseract
// nothing happens and nothing is said.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    property var texts: ({})      // path -> its text ("" = none)
    property var queue: []
    readonly property int most: 40

    signal found(string path)     // a picture with text in it was read

    function textOf(path) { return texts[path] || "" }
    // a few stray marks in a photograph are no text: some letters or digits in a row, and enough of them
    function worth(text) {        // (this engine has no \p{L}: a letter is what is no space, no ASCII sign and no typographic mark)
        const runs = text.match(/[^\s\x21-\x2f\x3a-\x40\x5b-\x60\x7b-\x7e\u00a1-\u00bf\u2000-\u2bff]{3,}/g) || []
        return runs.join("").length >= 6
    }

    function read(path) {
        if (!Config.screenshotText || !path || texts[path] !== undefined || queue.indexOf(path) >= 0) return
        queue = queue.concat([path]).slice(-10)
        next()
    }
    function next() {
        if (proc.running || queue.length === 0) return
        proc.path = queue[0]
        proc.command = ["sh", Quickshell.shellPath("scripts/ocr.sh"), "--file", proc.path]
        proc.running = true
    }
    function copy(path) { Quickshell.execDetached(["wl-copy", "--type", "text/plain;charset=utf-8", "--", textOf(path)]) }

    Process {
        id: proc
        property string path: ""
        stdout: StdioCollector { id: said }
        onExited: {
            const kept = Object.keys(root.texts).slice(-(root.most - 1)), out = ({})
            for (const k of kept) out[k] = root.texts[k]
            const text = String(said.text).trim()
            out[path] = root.worth(text) ? text : ""
            root.texts = out
            if (out[path] !== "") root.found(path)
            root.queue = root.queue.filter(p => p !== path)
            Qt.callLater(root.next)
        }
    }
}
