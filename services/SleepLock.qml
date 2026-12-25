// SleepLock.qml — "caffeine": keeps the machine awake while active.
//   * logind inhibitor (systemd-inhibit, elogind-inhibit): blocks suspend and idle actions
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

    // an app asked the system to keep the screen lit (bin/zoria-portal writes who); the screens' idle inhibitors follow
    readonly property bool lit: active || asked
    property bool asked: false
    FileView {
        path: Quickshell.env("XDG_RUNTIME_DIR") + "/zoria-awake.json"
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: { try { root.asked = JSON.parse(text()).length > 0 } catch (e) { root.asked = false } }
        onLoadFailed: root.asked = false
    }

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
            + "sh \"$1\" inhibit --who=zoria --why='sleep lock (zoria)' --what=" + root.what + " --mode=block sh -c \"$w\" & a=$!; "
            + "if [ ${ZORIA_COMPOSITOR:-kwin} = kwin ] && command -v kde-inhibit >/dev/null 2>&1; then kde-inhibit --power --screenSaver sh -c \"$w\" & b=$!; fi; "
            + "wait $a", "sh", Quickshell.shellPath("scripts/system.sh")]
        onExited: (code, status) => {
            // the inhibitor died on its own (e.g. polkit refused the lid lock)
            if (root.active) {
                root.active = false
                Quickshell.execDetached(["notify-send", "-a", "ZORIA", "-i", "dialog-warning",
                    "Sleep lock ended", "the inhibitor exited (" + code + ")"])
            }
        }
    }
}
