// CatOverview.qml — fastfetch start screen.
import QtQuick
import Quickshell
import qs.services

QtObject {
    required property var admin
    readonly property var def: ({
        key: "overview", label: "OVERVIEW", view: "text",
        query: () => "fastfetch 2>/dev/null || echo 'fastfetch not installed'",
        globalActions: [                                                  // plasmashell exists only in a KDE session
            { label: "FAILED UNITS", cmd: () => "systemctl --failed --no-pager; systemctl --user --failed --no-pager" },
            { label: "UPTIME", cmd: () => "uptime" },
            { label: "WHO", cmd: () => "who" },
            { label: "RESTART PLASMASHELL", kde: true, confirm: true, cmd: () => "systemctl --user restart plasma-plasmashell.service" },
            { label: "RELOAD SHELL", js: () => Quickshell.reload(true) }
        ].filter(a => !a.kde || !Compositor.nativeSession)
    })
}
