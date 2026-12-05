//@ pragma UseQApplication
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
    LazyLoader { active: HostLook.applied && Panels.hostKey === "notes"; NotesPanel {} }
    IpcHandler {
        target: "app"
        function close(): void { Panels.setOpen(Panels.hostKey, false) }
        function key(): string { return Panels.hostKey }
    }
    Component.onCompleted: if (Panels.hostKey === "") Qt.quit()
}
