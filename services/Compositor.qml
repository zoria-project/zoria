pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
Singleton {
    readonly property string desktop: String(Quickshell.env("XDG_CURRENT_DESKTOP")).toLowerCase()
    readonly property string backend: String(Quickshell.env("REVISH_COMPOSITOR") || "").trim().toLowerCase()
        || (desktop.indexOf("labwc") >= 0 ? "labwc" : desktop.indexOf("hyprland") >= 0 ? "hyprland" : desktop.indexOf("wayfire") >= 0 ? "wayfire" : "kwin")
    readonly property bool labwc: backend === "labwc"
    readonly property bool hyprland: backend === "hyprland"
    readonly property bool wayfire: backend === "wayfire"
    // Every non-KWin session shares the same lock script and logind logout.
    readonly property bool nativeSession: labwc || hyprland || wayfire
    function logout() {
        Quickshell.execDetached(labwc ? ["labwc", "--exit"]
            : hyprland ? ["sh", Quickshell.shellPath("scripts/hypr-dispatch.sh"), "hl.dsp.exit()", "exit"]
            : wayfire ? ["sh", "-c", "loginctl terminate-session \"$XDG_SESSION_ID\""]
            : ["dbus-send", "--session", "--type=method_call", "--dest=org.kde.Shutdown", "/Shutdown", "org.kde.Shutdown.logout"])
    }
    // Hibernate is offered only where logind says the machine can do it (it needs swap at least as large as the memory in use).
    property bool canHibernate: false
    function hibernate() { Quickshell.execDetached(["systemctl", "hibernate"]) }
    function suspend() { Quickshell.execDetached(["systemctl", "suspend"]) }
    Process {
        running: true
        command: ["busctl", "call", "org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", "CanHibernate"]
        stdout: StdioCollector { onStreamFinished: canHibernate = /"yes"/.test(text) }
    }
    function lock() { Quickshell.execDetached(nativeSession ? ["sh", Quickshell.shellPath("scripts/labwc-lock.sh")] : ["loginctl", "lock-session"]) }
}
