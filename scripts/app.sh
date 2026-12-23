#!/bin/sh
# app.sh NAME [ARGS…] — run one of ZORIA's own apps, bin/zoria-NAME (tools/apps: DRAGNET, INDEX, the music player). In a checkout the shell
# owns, an app whose source is newer than its program is built first (scripts/build-apps.sh), so the first start after a
# change takes a little longer; an installed ZORIA has them built already.
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
name=${1:?app.sh NAME [ARGS...]}
shift
case $name in dragnet) src=vendor/trawl ;; files) src=vendor/index ;; music) src=vendor/lacquer ;; *) src=vendor/$name ;; esac
if [ -w "$root" ] && { [ -f "$root/tools/apps/$name.cpp" ] || [ -d "$root/$src" ]; }; then
    sh "$root/scripts/build-apps.sh" --if-stale --only "$name" >/dev/null 2>"${XDG_RUNTIME_DIR:-/tmp}/zoria-build-$name.log"
fi
if [ ! -x "$root/bin/zoria-$name" ]; then
    up=$(printf %s "$name" | tr a-z A-Z)
    case $name in dragnet) part=trawl ;; files) part=index ;; music) part=lacquer ;; *) part=$name ;; esac
    if grep -qx "$part" "${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}/zoria/parts-out" 2>/dev/null; then
        msg="$(printf %s "$part" | tr a-z A-Z) was left out of this installation: ./install.sh --parts adds it"
        echo "app.sh: $msg" >&2
        notify-send -a "$name" "$(printf %s "$part" | tr a-z A-Z) LEFT OUT" "$msg" 2>/dev/null
        exit 1
    fi
    case $name in
        dragnet) needs="Qt 6 WebEngine: sudo pacman -S --needed qt6-webengine" ;;
        music) needs="ffmpeg (and mpv to play): sudo pacman -S --needed mpv ffmpeg" ;;
        locket) needs="Qt 6 with Svg, libgcrypt and zlib: sudo pacman -S --needed qt6-svg libgcrypt zlib" ;;
        sysadmin) needs="Qt 6 with Svg, and libvterm: sudo pacman -S --needed qt6-svg libvterm" ;;
        scrim) needs="Qt 6 with Svg, and layer-shell-qt: sudo pacman -S --needed qt6-svg layer-shell-qt" ;;
        *) needs="Qt 6" ;;
    esac
    msg="bin/zoria-$name is not built: sh scripts/build-apps.sh (needs $needs)"
    echo "app.sh: $msg" >&2
    notify-send -a "$name" -u critical "$up UNAVAILABLE" "$msg" 2>/dev/null
    exit 1
fi
exec "$root/bin/zoria-$name" "$@"
