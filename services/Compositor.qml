pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
Singleton {
    readonly property string desktop: String(Quickshell.env("XDG_CURRENT_DESKTOP")).toLowerCase()
    readonly property string backend: String((Quickshell.env("ZORIA_COMPOSITOR") || (Quickshell.env("ZORIA_TEST") ? "" : Quickshell.env("REVISH_COMPOSITOR") || Quickshell.env("ZAIAC_COMPOSITOR"))) || "").trim().toLowerCase()
        || (desktop.indexOf("labwc") >= 0 ? "labwc" : desktop.indexOf("hyprland") >= 0 ? "hyprland" : desktop.indexOf("wayfire") >= 0 ? "wayfire" : "kwin")
    readonly property bool labwc: backend === "labwc"
    readonly property bool hyprland: backend === "hyprland"
    readonly property bool wayfire: backend === "wayfire"
    // The three native backends share one logout entry point.
    readonly property bool nativeSession: labwc || hyprland || wayfire
    function logout() {
        Quickshell.execDetached(nativeSession ? ["sh", Quickshell.shellPath("scripts/logout.sh"), backend]
            : ["dbus-send", "--session", "--type=method_call", "--dest=org.kde.Shutdown", "/Shutdown", "org.kde.Shutdown.logout"])
    }
    // Hibernate is offered only where logind says the machine can do it (it needs swap at least as large as the memory in use).
    property bool canHibernate: false
    function hibernate() { power("hibernate") }
    function suspend() { power("suspend") }
    // suspend, hibernate, reboot, poweroff: by systemd, or by elogind where OpenRC starts the machine
    function power(what) { Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/system.sh"), what]) }
    Process {
        running: true
        command: ["sh", Quickshell.shellPath("scripts/system.sh"), "can-hibernate"]
        stdout: StdioCollector { onStreamFinished: canHibernate = text.trim() === "yes" }
    }
    function lock() { Quickshell.execDetached(nativeSession ? ["sh", Quickshell.shellPath("scripts/labwc-lock.sh")] : ["loginctl", "lock-session"]) }
}
