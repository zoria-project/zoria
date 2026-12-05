// SleepLock.qml — "caffeine": keeps the machine awake while active.
//   * logind inhibitor (systemd-inhibit): blocks suspend and idle actions
//     (+ the lid switch when Config.sleepLockLid is true)
//   * KDE inhibitor (kde-inhibit): PowerDevil stops dimming, screen-off and auto-lock
// Both helpers watch this shell's process and exit within ~2 s after it is gone, so a
// reloaded or crashed shell can never leave the machine unable to sleep.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    property bool active: false
    property real since: 0
    readonly property string what: Config.sleepLockLid ? "sleep:idle:handle-lid-switch" : "sleep:idle"

    function toggle() { setActive(!active) }
    function setActive(on) {
        if (on === active) return
        since = on ? Date.now() : 0
        active = on
    }

    Process {
        id: holder
        running: root.active
        // POSIX sh. The helpers run a watcher instead of `sleep infinity`: it ends as soon as
        // this sh is gone — also when the shell is reloaded or killed (SIGKILL skips traps).
        command: ["sh", "-c",
            "w=\"while kill -0 $$ 2>/dev/null; do sleep 2; done\"; a=''; b=''; "
            + "stop() { for p in $a $b; do pkill -P \"$p\" 2>/dev/null; kill \"$p\" 2>/dev/null; done; exit 0; }; "
            + "trap stop TERM INT HUP; "
            + "systemd-inhibit --who=revish --why='sleep lock (revish)' --what=" + root.what + " --mode=block sh -c \"$w\" & a=$!; "
            + "if [ ${REVISH_COMPOSITOR:-kwin} = kwin ] && command -v kde-inhibit >/dev/null 2>&1; then kde-inhibit --power --screenSaver sh -c \"$w\" & b=$!; fi; "
            + "wait $a"]
        onExited: (code, status) => {
            // the inhibitor died on its own (e.g. polkit refused the lid lock)
            if (root.active) {
                root.active = false
                Quickshell.execDetached(["notify-send", "-a", "ReviSH", "-i", "dialog-warning",
                    "Sleep lock ended", "systemd-inhibit exited (" + code + ")"])
            }
        }
    }
}
