// FileFinder.qml — files by their names, for the launcher (the user, 2026-12-22): bin/zoria-helper find reads the names of
// the home folder once when the first letter is typed, answers each next one at once, and ends with the launcher. In a test
// it finds nothing but what is under ZORIA_FIND_ROOT, so no picture ever shows a real home.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root
    // the question, as tools/helper/find.cpp takes it: words; a folder, a tab and words; or a path being typed ("~/No")
    property string words: ""
    property string answered: ""       // the words `found` and `more` belong to
    property var found: []             // [{ path, name, place, dir, size, when, program, picture }], three at most
    property int more: 0               // how many others hold the words
    property bool index: false         // INDEX is there to show them
    property bool done: false          // every name has been read: what is not found is not there
    property string exact: ""          // the typed path is this folder
    signal labelled(string folder)     // the typed text is this folder, a space and words
    readonly property string home: Quickshell.env("ZORIA_FIND_ROOT") || Quickshell.env("HOME") || "/"

    function look(text) {
        words = String(text || "")
        if (words === "") { answered = ""; exact = ""; found = []; more = 0; return }
        if (!helper.running) { if (!helper.gone) helper.running = true }
        else helper.ask()
    }
    function stop() { look(""); helper.gone = false; if (helper.running) helper.stdinEnabled = false }
    // Enter: a folder and what could run are shown in the file manager, anything else opens in its own program
    function open(f) {
        if (f.dir) Icons.openFolder(f.path)
        else if (f.program) Icons.openFolder(f.path, true)
        else Quickshell.execDetached(["xdg-open", f.path])
    }
    function full(folder) { return folder.replace(/^~/, home) }
    function showAll(text, folder) { Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/open-folder.sh"), "--search", text, full(folder || "~")]) }

    Process {
        id: helper
        property bool gone: false      // it ended by itself: not asked again until the launcher is opened anew
        function ask() { if (root.words.length >= 2) write(root.words + "\n") }
        command: [Quickshell.shellPath("bin/zoria-helper"), "find"]
        stdinEnabled: true
        onStarted: ask()
        onExited: {
            gone = stdinEnabled
            stdinEnabled = true
            if (!gone && root.words !== "") running = true         // the launcher was opened again meanwhile
        }
        stdout: SplitParser {
            onRead: line => {
                let a = null
                try { a = JSON.parse(line) } catch (e) { return }
                if (a.words !== root.words) return
                root.index = a.index
                root.done = a.done
                root.exact = a.exact || ""
                root.more = a.more
                root.answered = a.words
                root.found = a.files
                if (a.label) root.labelled(a.label)
            }
        }
    }
}
