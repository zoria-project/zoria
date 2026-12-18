// CatOverview.qml — fastfetch start screen.
import QtQuick
import Quickshell
import qs.config
import qs.services

QtObject {
    required property var admin
    readonly property var def: ({
        key: "overview", label: "OVERVIEW", view: "text",
        // as fish's fastfetch (integrations/fish/conf.d/zoria.fish): the preset's fetch while "the preset's fetch" is on
        // (its config sits in the cache then), else your own ~/.config/fastfetch as it is
        query: () => {
            const preset = Config.presetFetch && FetchLogo.target !== "" ? FetchLogo.configTarget : ""
            return (preset !== "" ? "f='" + preset + "'; if [ -r \"$f\" ]; then fastfetch --config \"$f\"; else fastfetch; fi" : "fastfetch")
                + " 2>/dev/null || echo 'fastfetch not installed'"
        },
        globalActions: [                                                  // plasmashell exists only in a KDE session
            { label: "FAILED UNITS", cmd: () => "systemctl --failed --no-pager; systemctl --user --failed --no-pager" },
            { label: "UPTIME", cmd: () => "uptime" },
            { label: "WHO", cmd: () => "who" },
            { label: "RESTART PLASMASHELL", kde: true, confirm: true, cmd: () => "systemctl --user restart plasma-plasmashell.service" },
            { label: "RELOAD SHELL", js: () => ShellLock.reload(true) }
        ].filter(a => !a.kde || !Compositor.nativeSession)
    })
}
