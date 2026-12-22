#!/bin/sh
# Exercise real Quickshell Process signals with a local downloader and child.
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
export HOME=$d XDG_RUNTIME_DIR=$d XDG_CONFIG_HOME=$d XDG_CACHE_HOME=$d/cache
export QT_QPA_PLATFORMTHEME=basic QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software
export DBUS_SESSION_BUS_ADDRESS=unix:path=$d/bus PATH="$d:$PATH"
mkdir "$d/config" "$d/services"
cp services/Download*.qml services/Download*.js "$d/services/"
cat >"$d/config/Config.qml" <<'QML'
pragma Singleton
import QtQuick
QtObject { property int downloadParallel: 1; property string downloadDir: "out" }
QML
cat >"$d/services/Panels.qml" <<'QML'
pragma Singleton
import QtQuick
QtObject { function isOpen(key) { return false } function hosted(key) { return false } }
QML
cat >"$d/services/Icons.qml" <<'QML'
pragma Singleton
import QtQuick
QtObject { function openFolder(path, select) {} }
QML
# the mirror to SIPHON's own window: here there is only the shell's side, which forwards nothing
cat >"$d/services/HostedMirror.qml" <<'QML'
import QtQuick
QtObject {
    property string key
    property var state
    property bool inApp: false
    property bool synced: false
    property bool applying: false
    signal received(var s)
    function forward(fn, args, hold) { return false }
}
QML
cat >"$d/yt-dlp" <<'BASH'
#!/bin/bash
if [[ -f "$HOME/once" ]]; then echo "TITLE finished"; exit 0; fi
touch "$HOME/once"
bash -c 'trap "touch $HOME/stopped; exit 0" TERM; echo "TITLE ready"; sleep 12' &
wait
BASH
printf '#!/bin/sh\nexit 0\n' >"$d/notify-send"
chmod +x "$d/yt-dlp" "$d/notify-send"
cat >"$d/shell.qml" <<'QML'
import QtQuick
import Quickshell
import qs.services
ShellRoot {
    Timer {
        interval: 30; repeat: true; running: true
        property int stage: 0
        property var first
        onTriggered: {
            if (stage === 0 && Downloads.has("yt-dlp")) {
                Downloads.add("https://example.org/a", "video")
                Downloads.add("https://example.org/b", "video")
                first = Downloads.jobs[0]
                const second = Downloads.jobs[1]
                Downloads.cancel(second)
                if (second.status !== "cancelled") throw Error("queued cancel")
                Downloads.clearFinished()
                stage++
            } else if (stage === 1 && first.title === "ready") {
                Downloads.cancel(first)
                Downloads.retry(first)
                Downloads.clearFinished()
                if (first.status !== "cancelling" || Downloads.runningCount !== 1 || Downloads.jobs.length !== 1)
                    throw Error("slot or retry race")
                stage++
            } else if (stage === 2 && first.status === "cancelled") {
                Downloads.retry(first)
                stage++
            } else if (stage === 3 && first.status === "done") {
                Downloads.add("https://example.org/c", "video")
                first = Downloads.jobs[1]
                Downloads.cancel(first)
                stage++
            } else if (stage === 4 && first.status === "cancelled") {
                console.log("SIPHON_CANCEL_OK")
                Qt.quit()
            }
        }
    }
}
QML
timeout -k 1 9 qs --no-color -p "$d" >"$d/log" 2>&1 || { tail -30 "$d/log"; exit 1; }
grep SIPHON_CANCEL_OK "$d/log"
test -f "$d/stopped"
