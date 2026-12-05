// PanelLoader.qml — a window built when it is first wanted and let go a while after it closes. Closed panels cost nothing:
// built at every start, the floating panels and the admin panel were about 140 MB of the shell's memory and several
// seconds of its start, for windows most sessions never open. A panel opened again within `linger` is still there and
// opens at once; `sticky` keeps it for good once built (the admin panel: its terminal may be running something).
//
//   PanelLoader { wanted: Panels.isOpen("notes"); NotesPanel {} }
import QtQuick
import Quickshell

LazyLoader {
    id: root
    property bool wanted: false
    property bool sticky: false
    property int linger: 120000
    property bool kept: false
    active: wanted || kept
    onWantedChanged: {
        if (wanted) { kept = true; release.stop() }
        else if (!sticky) release.restart()
    }
    Component.onCompleted: if (wanted) kept = true
    // a property, not a child: a LazyLoader's children are what it builds
    property Timer release: Timer { interval: root.linger; onTriggered: root.kept = false }
}
