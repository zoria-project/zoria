// TypingSounds.qml — the clack of typing (services/Sounds.qml) in the text fields of the window it is put in, and only there:
// what it hears is the window's focused field changing, one character at a time. A key adds a character, Space a space,
// Backspace and Delete take one away, Enter is a new line or the field's "accepted". Pasting, clearing, a field filled in by
// the shell itself and a password field make no sound. Put one in each shell window that has fields of its own.
import QtQuick
import qs.services

Item {
    id: root
    visible: false
    readonly property Item field: Window.activeFocusItem
    // the field's text, or null for what is not a plain text field (asked each time: focus moves before bindings follow)
    function textOf(f) {
        return f && typeof f.text === "string" && (f.echoMode === undefined || f.echoMode === TextInput.Normal) ? f.text : null
    }
    property string before: ""
    onFieldChanged: before = textOf(field) ?? ""

    Connections {
        target: root.textOf(root.field) !== null ? root.field : null
        ignoreUnknownSignals: true
        function onTextChanged() {
            const now = root.textOf(root.field)
            if (now === null) return
            const grew = now.length - root.before.length
            if (grew === 1) {
                let at = 0                                        // the first place the two differ is what was typed
                while (at < root.before.length && now[at] === root.before[at]) at++
                const c = now[at]
                Sounds.play(c === "\n" || c === " " ? "enter" : c === " " ? "space" : "key")
            } else if (grew === -1) {
                Sounds.play("back")
            }
            root.before = now
        }
        function onAccepted() { Sounds.play("enter") }
    }
}
