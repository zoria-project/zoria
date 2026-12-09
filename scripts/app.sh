#!/bin/sh
# app.sh NAME [ARGS…] — run one of ReviSH's own apps, bin/revish-NAME (tools/apps: DRAGNET, INDEX, the music player). In a checkout the shell
# owns, an app whose source is newer than its program is built first (scripts/build-apps.sh), so the first start after a
# change takes a little longer; an installed ReviSH has them built already.
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
name=${1:?app.sh NAME [ARGS...]}
shift
if [ -w "$root" ] && [ -f "$root/tools/apps/$name.cpp" ]; then
    sh "$root/scripts/build-apps.sh" --if-stale --only "$name" >/dev/null 2>"${XDG_RUNTIME_DIR:-/tmp}/revish-build-$name.log"
fi
if [ ! -x "$root/bin/revish-$name" ]; then
    up=$(printf %s "$name" | tr a-z A-Z)
    case $name in
        dragnet) needs="Qt 6 WebEngine: sudo pacman -S --needed qt6-webengine" ;;
        music) needs="ffmpeg (and mpv to play): sudo pacman -S --needed mpv ffmpeg" ;;
        *) needs="Qt 6" ;;
    esac
    msg="bin/revish-$name is not built: sh scripts/build-apps.sh (needs $needs)"
    echo "app.sh: $msg" >&2
    notify-send -a "$name" -u critical "$up UNAVAILABLE" "$msg" 2>/dev/null
    exit 1
fi
exec "$root/bin/revish-$name" "$@"
