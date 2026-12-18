#!/bin/sh
# kbd.sh — KDE keyboard layouts over D-Bus.
#   kbd.sh state -> "IDX <n>" and "LAYOUTS pl us ..."
#   kbd.sh next  -> switch to the next layout
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_COMPOSITOR:-}${ZORIA_TEST:-}" ] || { ZORIA_COMPOSITOR=${REVISH_COMPOSITOR:-${ZAIAC_COMPOSITOR:-}}; [ -n "$ZORIA_COMPOSITOR" ] || unset ZORIA_COMPOSITOR; }
case "${ZORIA_COMPOSITOR:-}" in
    labwc) exec "$(dirname "$0")/../bin/zoria-helper" labwc keyboard "$1" ;;
    hyprland|wayfire) exec "$(dirname "$0")/../bin/zoria-helper" keyboard "$ZORIA_COMPOSITOR" "$1" ;;
esac
case "$1" in
state)
    idx=$(dbus-send --session --print-reply --dest=org.kde.keyboard /Layouts org.kde.KeyboardLayouts.getLayout 2>/dev/null | awk '/uint32/{print $2}')
    list=$(dbus-send --session --print-reply --dest=org.kde.keyboard /Layouts org.kde.KeyboardLayouts.getLayoutsList 2>/dev/null \
        | awk -F'"' '/string/{ n++; if (n % 3 == 1) printf "%s ", $2 }')
    echo "IDX ${idx:-0}"
    echo "LAYOUTS $list"
    ;;
next)
    dbus-send --session --type=method_call --dest=org.kde.keyboard /Layouts org.kde.KeyboardLayouts.switchToNextLayout
    ;;
esac
