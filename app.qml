//@ pragma NativeTextRendering
// app.qml — one of the shell's applications in a process of its own (services/Panels.qml, "hosted"; ROADMAP 22):
//   REVISH_APP=notes qs -p app.qml
// The same panel the shell used to build inside itself, with only the services it touches. The shell starts it, asks it to
// close over IPC (so it saves first) and learns from its exit that it is gone; a crash here takes nothing else down.
import QtQuick
import Quickshell
import Quickshell.Io
import qs.services
import qs.modules.panels

ShellRoot {
    readonly property string app: HostLook.applied ? Panels.hostKey : ""
    LazyLoader { active: app === "notes"; NotesPanel {} }             // SCRIBE
    LazyLoader { active: app === "media"; MediaPanel {} }             // TAPEDECK
    LazyLoader { active: app === "strata"; StrataPanel {} }           // STRATA: reads the day the shell records
    LazyLoader { active: app === "sched"; SchedPanel {} }             // ALMANAC
    IpcHandler {
        target: "app"
        function close(): void { Qt.quit() }
        function hide(): void { Panels.hostHidden = true }
        function reveal(): void { Panels.setOpen(Panels.hostKey, true); Panels.activated(Panels.hostKey) }      // not "show": qs ipc has a command of that name
        function key(): string { return Panels.hostKey }
        // TAPEDECK's cover: "color" or "mono" (what its COLOR / MONO button switches); anything else only asks
        // STRATA: what played, looked through: "order", "song", "artist", or "" for the day itself; and the words to find by
        function plays(mode: string, filter: string): string { Journal.playsMode = mode; Journal.playsFilter = filter; return JSON.stringify(Journal.playRows(Journal.view.music || [], mode || "order", filter)) }
        function cover(how: string): string { if (how === "mono" || how === "color") Media.colorArt = how === "color"; return Media.colorArt ? "color" : "mono" }
    }
    Component.onCompleted: if (Panels.hostKey === "") Qt.quit()
    // It belongs to one shell: when that shell is gone (a crash, a logout) so is this, or the next shell would start a second.
    Process {
        running: (Quickshell.env("REVISH_SHELL_PID") || "") !== ""
        command: ["tail", "--pid=" + Quickshell.env("REVISH_SHELL_PID"), "-f", "/dev/null"]
        onExited: Qt.quit()
    }
}
