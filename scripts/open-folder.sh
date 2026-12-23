#!/bin/sh
# open-folder.sh — open a directory, trash:/// or reveal a file (--select) in the configured file manager
# inside the session's private profile (XDG_CONFIG_HOME), so Dolphin, Nemo and zoria-files always follow the active
# ZORIA preset and trash:/// never falls through to a web browser (ROADMAP 40, 42, 43, 50).
#
#   open-folder.sh [--fm COMMAND] [--select] PATH_OR_TRASH
#   open-folder.sh --search TEXT FOLDER           names with the text, in INDEX whatever the file manager is: it is asked by name
set -u
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$here/.." && pwd)
fm=""
select_mode=0
search=""

while [ $# -gt 0 ]; do
    case "$1" in
        --fm) fm=${2:-}; shift; [ $# -eq 0 ] || shift ;;
        --select) select_mode=1; shift ;;
        --search) search=${2:-}; shift; [ $# -eq 0 ] || shift ;;
        --) shift; break ;;
        *) break ;;
    esac
done

target=${1:-"$HOME"}
case "$target" in
    "~"/*) target="$HOME/${target#\~/}" ;;
    "~") target="$HOME" ;;
esac

# FILE:LINE or FILE:LINE:COLUMN, as a compiler says it, is the file; a file really named so stays itself
if [ "$select_mode" = 1 ] && [ ! -e "$target" ]; then
    _file=$(printf '%s\n' "$target" | sed -E 's/:[1-9][0-9]*(:[1-9][0-9]*)?$//')
    if [ -e "$_file" ]; then target=$_file; fi
fi

if [ -z "$fm" ]; then
    cfg="${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}/zoria/settings.json"
    if [ -r "$cfg" ]; then
        fm=$(sed -n 's/.*"config\.fileManager"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' "$cfg" | head -n 1)
    fi
fi
[ -n "$fm" ] || fm=zoria-files            # INDEX, the shell's own

# Apply session private profile environment so Qt/KDE (Dolphin, Ark) and GTK (Nemo) use the preset's look
profile=$("$root/bin/zoria-helper" profile path 2>/dev/null || true)
if [ -n "$profile" ] && [ -d "$profile" ]; then
    export ZORIA_BASE_CONFIG_HOME="${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
    export XDG_CONFIG_HOME="$profile"
    export QT_QPA_PLATFORMTHEME="${QT_QPA_PLATFORMTHEME:-$(sh "$(dirname "$0")/qt-theme.sh")}"
fi

[ -z "$search" ] || exec sh "$here/app.sh" files --search "$search" "$target"

# "system": whatever the desktop opens folders with (the freedesktop default for a folder), asked through xdg-open
if [ "$fm" = system ]; then
    case "$target" in trash:*) exec gio open "$target" ;; esac
    if [ "$select_mode" = 1 ] && [ ! -d "$target" ]; then target=$(dirname -- "$target"); fi
    exec xdg-open "$target"
fi

fm_bin=${fm%% *}
case "$fm_bin" in
    zoria-files|zoria-files|files)
        if [ "$select_mode" = 1 ]; then
            exec sh "$here/app.sh" files --select "$target"
        else
            exec sh "$here/app.sh" files "$target"
        fi
        ;;
esac

if ! command -v "$fm_bin" >/dev/null 2>&1; then
    for cand in nemo dolphin thunar pcmanfm-qt pcmanfm nautilus caja; do
        if command -v "$cand" >/dev/null 2>&1; then fm_bin=$cand; break; fi
    done
    if ! command -v "$fm_bin" >/dev/null 2>&1 && [ -x "$root/bin/zoria-files" -o -f "$root/vendor/index/src/index.cpp" ]; then
        if [ "$select_mode" = 1 ]; then exec sh "$here/app.sh" files --select "$target"; else exec sh "$here/app.sh" files "$target"; fi
    fi
fi

# Trash handling: never pass trash:/// to xdg-open (which can open a web browser when browser claims unknown schemes)
if [ "$target" = "trash:///" ] || [ "$target" = "trash:/" ] || [ "$target" = "trash:" ]; then
    trash_dir="${XDG_DATA_HOME:-$HOME/.local/share}/Trash/files"
    mkdir -p "$trash_dir" "${XDG_DATA_HOME:-$HOME/.local/share}/Trash/info" 2>/dev/null || true
    case "$fm_bin" in
        dolphin) exec "$fm_bin" "trash:/" ;;
        nemo|nautilus|thunar|pcmanfm|pcmanfm-qt|caja) exec "$fm_bin" "trash:///" ;;
        *) exec "$fm_bin" "$trash_dir" ;;
    esac
fi

if [ "$select_mode" = 1 ]; then
    case "$fm_bin" in
        dolphin|nemo|nautilus) exec "$fm_bin" --select "$target" ;;
        *) [ -d "$target" ] && exec "$fm_bin" "$target" || exec "$fm_bin" "$(dirname -- "$target")" ;;
    esac
fi

if [ -d "$target" ]; then
    exec "$fm_bin" "$target"
fi
exec xdg-open "$target"
