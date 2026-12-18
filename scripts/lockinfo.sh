#!/bin/sh
# lockinfo.sh — run by the shell at startup, only does something when the ZORIA
# lock screen is installed (extras/install-lockscreen.sh):
#   1. writes BootTime.qml (boot time, hostname, login) that the lock screen reads for its uptime
#   2. re-links the shadow shell package, so Plasma updates that add files keep working
SYS=/usr/share/plasma/shells/org.kde.plasma.desktop
DST="${XDG_DATA_HOME:-$HOME/.local/share}/plasma/shells/org.kde.plasma.desktop"
[ -f "$DST/.zoria" ] || [ -f "$DST/.zaiac" ] || [ -f "$DST/.revish" ] || [ -f "$DST/.gits-unix" ] || exit 0

# 2. keep every entry of the system package linked (except our lockscreen)
if [ -d "$SYS" ]; then
    for e in "$SYS"/* "$SYS"/.[!.]*; do
        [ -e "$e" ] || continue
        n=$(basename "$e")
        [ "$n" = contents ] && continue
        [ -e "$DST/$n" ] || ln -s "$e" "$DST/$n"
    done
    for e in "$SYS"/contents/*; do
        n=$(basename "$e")
        [ "$n" = lockscreen ] && continue
        [ -e "$DST/contents/$n" ] || ln -s "$e" "$DST/contents/$n"
    done
    # Drop links whose target disappeared — but only while the system package is really
    # there. During a Plasma upgrade its files can vanish for a moment, and pruning then
    # would leave a shadow package with no Desktop.qml: no wallpaper, no desktop at all.
    if [ -e "$SYS/metadata.json" ]; then
        for l in "$DST"/* "$DST"/contents/*; do
            [ -L "$l" ] && [ ! -e "$l" ] && rm -f "$l"
        done
    fi
fi

# 1. boot info (rewritten only when it changes)
dir="$DST/contents/lockscreen"
[ -d "$dir" ] || exit 0
btime=$(awk '/^btime/ { print $2 }' /proc/stat)
host=$(cat /proc/sys/kernel/hostname 2>/dev/null || uname -n)
user=${USER:-$(id -un)}
new="import QtQuick
QtObject {
    readonly property real btime: ${btime:-0}
    readonly property string host: \"$(printf '%s' "$host" | tr -d '"\\')\"
    readonly property string user: \"$(printf '%s' "$user" | tr -d '"\\')\"
}"
[ "$(cat "$dir/BootTime.qml" 2>/dev/null)" = "$new" ] || printf '%s\n' "$new" > "$dir/BootTime.qml"
