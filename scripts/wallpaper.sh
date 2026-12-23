#!/bin/sh
# wallpaper.sh — read and set Plasma's wallpaper. User-level, no root, nothing hardcoded:
# the current one is whatever Plasma says it is.
#
#   wallpaper.sh current            -> the path Plasma is showing (empty if unknown)
#   wallpaper.sh list <dir>         -> image files in that directory, one per line
#   wallpaper.sh set <file>
#   wallpaper.sh random <dir>       -> pick one that is not the current one, and set it
set -u

# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_COMPOSITOR:-}${ZORIA_TEST:-}" ] || { ZORIA_COMPOSITOR=${REVISH_COMPOSITOR:-${ZAIAC_COMPOSITOR:-}}; [ -n "$ZORIA_COMPOSITOR" ] || unset ZORIA_COMPOSITOR; }
CFG="${XDG_CONFIG_HOME:-$HOME/.config}"
SRC="$CFG/plasma-org.kde.plasma.desktop-appletsrc"

# A containment carries settings for every wallpaper plugin it has ever used, so the file
# holds several Image= keys and only the one under `wallpaperplugin` is on screen.
# zoria-helper palette knows how to pick the right one — do not grep this file by hand.
HERE=$(cd "$(dirname "$0")" && pwd)
native() { case "${ZORIA_COMPOSITOR:-}" in labwc|hyprland|wayfire) return 0 ;; esac; return 1; }   # the shell draws the wallpaper itself
current() { if native; then "$HERE/../bin/zoria-helper" labwc wallpaper current; return; fi; "$HERE/../bin/zoria-helper" palette --current 2>/dev/null; }
plugin() { "$HERE/../bin/zoria-helper" palette --plugin 2>/dev/null; }

list() {
    d=${1:-$HOME/Pictures/Wallpapers}
    case "$d" in "~"*) d="$HOME${d#\~}" ;; esac
    [ -d "$d" ] || return 0
    find "$d" -maxdepth 2 -type f \
        \( -iname '*.jpg' -o -iname '*.jpeg' -o -iname '*.png' -o -iname '*.webp' -o -iname '*.avif' \) \
        2>/dev/null | sort
}

setit() {
    f=$1
    case "$f" in "~"*) f="$HOME${f#\~}" ;; esac
    [ -f "$f" ] || { echo "no such image: $f" >&2; exit 1; }
    if native; then "$HERE/../bin/zoria-helper" labwc wallpaper set "$f"; return; fi
    # Setting a single picture switches the containment to org.kde.image. If the desktop
    # runs something else — a slideshow, potd, an animated plugin — that would quietly
    # throw away its configuration, so say so instead and let the user decide.
    p=$(plugin)
    if [ -n "$p" ] && [ "$p" != "org.kde.image" ] && [ "${FORCE:-0}" != "1" ]; then
        echo "the desktop runs the '$p' wallpaper plugin — setting one image would replace it. Pass force to do it anyway." >&2
        exit 2
    fi
    if command -v plasma-apply-wallpaperimage >/dev/null 2>&1; then
        plasma-apply-wallpaperimage "$f" >/dev/null 2>&1 && { echo "$f"; return; }
    fi
    # fall back to asking plasmashell directly
    q=$(printf '%s' "$f" | sed "s/[\\\\']/\\\\&/g")          # a quote in the name stays in the name
    for b in qdbus6 qdbus qdbus-qt6; do
        command -v "$b" >/dev/null 2>&1 || continue
        "$b" org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell.evaluateScript "
            var all = desktops();
            for (var i = 0; i < all.length; i++) {
                all[i].wallpaperPlugin = 'org.kde.image';
                all[i].currentConfigGroup = ['Wallpaper', 'org.kde.image', 'General'];
                all[i].writeConfig('Image', 'file://$q');
            }" >/dev/null 2>&1 && { echo "$f"; return; }
    done
    echo "could not set the wallpaper (is this a Plasma session?)" >&2
    exit 1
}

case "${1:-current}" in
current) current ;;
list) list "${2:-}" ;;
set) [ "${3:-}" = force ] && FORCE=1; setit "${2:?usage: wallpaper.sh set <file> [force]}" ;;
random)
    [ "${3:-}" = force ] && FORCE=1
    cur=$(current)
    files=$(list "${2:-}")
    [ -n "$files" ] || { echo "no images in ${2:-~/Pictures/Wallpapers}" >&2; exit 1; }
    pick=$(printf '%s\n' "$files" | grep -vxF "$cur" | shuf -n 1 2>/dev/null)
    [ -n "$pick" ] || pick=$(printf '%s\n' "$files" | shuf -n 1 2>/dev/null)
    [ -n "$pick" ] || pick=$(printf '%s\n' "$files" | head -n 1)
    setit "$pick"
    ;;
plugin) plugin ;;
*) echo "usage: wallpaper.sh current | plugin | list <dir> | set <file> [force] | random <dir> [force]" >&2; exit 1 ;;
esac
