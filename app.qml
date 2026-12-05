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
        function close(): void { Panels.setOpen(Panels.hostKey, false) }
        function key(): string { return Panels.hostKey }
    }
    Component.onCompleted: if (Panels.hostKey === "") Qt.quit()
}
