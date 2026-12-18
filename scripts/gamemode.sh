#!/bin/sh
# gamemode.sh — turn KWin's eye candy off for games and back on afterwards.
# Only kwinrc (your own config) plus a reconfigure: no root, nothing system-wide,
# and the previous values are kept in a small state file so "off" restores exactly them.
#   gamemode.sh on | off | status
set -u
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_COMPOSITOR:-}${ZORIA_TEST:-}" ] || { ZORIA_COMPOSITOR=${REVISH_COMPOSITOR:-${ZAIAC_COMPOSITOR:-}}; [ -n "$ZORIA_COMPOSITOR" ] || unset ZORIA_COMPOSITOR; }
case "${ZORIA_COMPOSITOR:-}" in labwc|hyprland|wayfire)
    echo "${ZORIA_COMPOSITOR}: direct scan-out is handled by the compositor; shell overlays follow Game mode"
    exit 0 ;;
esac

STATE="${XDG_STATE_HOME:-$HOME/.local/state}/zoria"
mkdir -p "$STATE"
F="$STATE/gamemode.env"

W=""; R=""
for b in kwriteconfig6 kwriteconfig5; do command -v "$b" >/dev/null 2>&1 && { W="$b"; break; }; done
for b in kreadconfig6 kreadconfig5; do command -v "$b" >/dev/null 2>&1 && { R="$b"; break; }; done
[ -n "$W" ] || { echo "kwriteconfig not found"; exit 0; }

read_key() { "$R" --file kwinrc --group "$1" --key "$2" 2>/dev/null; }
write_key() { "$W" --file kwinrc --group "$1" --key "$2" "$3"; }
reconfigure() {
    for b in qdbus6 qdbus qdbus-qt6; do
        command -v "$b" >/dev/null 2>&1 && { "$b" org.kde.KWin /KWin reconfigure >/dev/null 2>&1 && return 0; }
    done
    return 1
}

case "${1:-status}" in
on)
    [ -f "$F" ] || {
        {
            echo "BLUR=$(read_key Plugins blurEnabled)"
            echo "CONTRAST=$(read_key Plugins contrastEnabled)"
            echo "ANIM=$(read_key KDE AnimationDurationFactor)"
        } >"$F"
    }
    write_key Plugins blurEnabled false
    write_key Plugins contrastEnabled false
    write_key KDE AnimationDurationFactor 0
    reconfigure && echo "kwin: effects off" || echo "kwin: config written, reconfigure failed"
    ;;
off)
    BLUR=""; CONTRAST=""; ANIM=""
    # shellcheck source=/dev/null
    [ -f "$F" ] && . "$F"
    write_key Plugins blurEnabled "${BLUR:-true}"
    write_key Plugins contrastEnabled "${CONTRAST:-true}"
    if [ -n "${ANIM:-}" ]; then
        write_key KDE AnimationDurationFactor "$ANIM"
    else
        "$W" --file kwinrc --group KDE --key AnimationDurationFactor --delete 2>/dev/null ||
            write_key KDE AnimationDurationFactor 1
    fi
    rm -f "$F"
    reconfigure && echo "kwin: effects back" || echo "kwin: config written, reconfigure failed"
    ;;
status)
    [ -f "$F" ] && echo "game mode on" || echo "game mode off"
    ;;
*)
    echo "usage: gamemode.sh on|off|status" >&2; exit 1 ;;
esac
