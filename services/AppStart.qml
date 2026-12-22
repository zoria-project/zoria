// AppStart.qml — starts an application from its desktop entry. Quickshell runs the command as it is, so a program that
// needs a terminal (Terminal=true: btop, vim) would start with none and never be seen: it gets the terminal your keys
// open. One made an application of its own (Settings → Terminal apps) says Terminal=false and brings its window itself.
pragma Singleton
import QtQuick
import Quickshell
import qs.config

Singleton {
    function run(entry) {
        if (!entry) return
        if (!entry.runInTerminal) { entry.execute(); return }
        const argv = String(Config.terminal).trim().split(/\s+/).concat(["-e"])
        for (const a of entry.command) argv.push(String(a))
        Quickshell.execDetached(["env", "-C", String(entry.workingDirectory || Quickshell.env("HOME"))].concat(argv))
    }
}
