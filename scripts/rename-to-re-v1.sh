#!/bin/sh
# rename-to-re-v1.sh — the checkout moves from ~/.config/quickshell/gits-unix to ~/.config/quickshell/re-v1 (Q14).
#
# It moves, never copies or deletes. A symlink gits-unix -> re-v1 stays behind, so whatever still names the old path
# (generated compositor files, a login-screen entry, `qs -c gits-unix` from habit) keeps working. The shell's saved
# state moves with it: Quickshell keys it by the MD5 of the path to shell.qml, so the folder under the old key moves to
# the new key and the old key becomes a symlink to it. An autostart entry that starts `qs -c gits-unix` is pointed at
# the new name. The private profiles of the Hyprland, Wayfire and labwc sessions keep a state of their own
# (~/.local/state/re-v1/<profile>/quickshell): it moves the same way. Run again after the move, it only moves state that
# was left behind. ~/.config/gits-unix-extras is left where it is: KDE's lock screen may be installed from it, and the
# shell reads it there when ~/.config/re-v1-extras does not exist (services/Lock.qml).
#
#   sh scripts/rename-to-re-v1.sh            do it (refuses while a shell runs from the checkout)
#   sh scripts/rename-to-re-v1.sh rollback   put everything back
set -eu

CFG=${XDG_CONFIG_HOME:-$HOME/.config}
STATEHOME=${XDG_STATE_HOME:-$HOME/.local/state}
STATE=$STATEHOME/quickshell/by-shell
OLD=$CFG/quickshell/gits-unix
NEW=$CFG/quickshell/re-v1

key() { printf '%s' "$1/shell.qml" | md5sum | cut -c1-32; }
running() {     # a Quickshell process started from this checkout, by either name
    for p in $(pgrep -x qs; pgrep -x quickshell; pgrep -x "Qs (ReviSH)"); do
        { tr '\0' ' ' </proc/"$p"/cmdline; readlink /proc/"$p"/cwd; } 2>/dev/null | grep -Eq "gits-unix|re-v1" && return 0
    done
    return 1
}
autostart() {   # autostart entries that start the shell by name: from $1 to $2
    for f in "$CFG"/autostart/*.desktop; do
        [ -f "$f" ] && grep -q "qs -c $1\b" "$f" && sed -i "s/qs -c $1\b/qs -c $2/" "$f" && echo "   autostart: $f"
    done
    return 0
}
OLDKEY=$(key "$OLD")
NEWKEY=$(key "$NEW")
states() {      # every by-shell folder: the desktop's own and each session profile's
    echo "$STATE"
    for d in "$STATEHOME"/re-v1/*/quickshell/by-shell; do [ -d "$d" ] && echo "$d"; done
    return 0
}
move_state() {  # $1: by-shell folder; the state under the old key moves to the new one, the old key points at it
    if [ -d "$1/$OLDKEY" ] && [ ! -L "$1/$OLDKEY" ]; then
        if [ -e "$1/$NEWKEY" ]; then
            echo "!! $1/$NEWKEY exists already: the saved state stays under $OLDKEY"
        else
            mv "$1/$OLDKEY" "$1/$NEWKEY"
            ln -s "$NEWKEY" "$1/$OLDKEY"
            echo "   saved state: $1/$OLDKEY -> $NEWKEY"
        fi
    fi
}
restore_state() {
    if [ -L "$1/$OLDKEY" ] && [ -d "$1/$NEWKEY" ]; then
        rm "$1/$OLDKEY"
        mv "$1/$NEWKEY" "$1/$OLDKEY"
    fi
}

case "${1:-run}" in
run)
    if [ -L "$OLD" ] && [ -d "$NEW" ]; then
        echo "already renamed: $NEW"
        for d in $(states); do move_state "$d"; done      # state a first run left behind
        exit 0
    fi
    [ -d "$OLD" ] && [ ! -L "$OLD" ] || { echo "!! $OLD is not a folder"; exit 1; }
    [ ! -e "$NEW" ] || { echo "!! $NEW exists already: move it away first"; exit 1; }
    if running; then echo "!! a shell runs from the checkout: stop it first (qs -c gits-unix kill)"; exit 1; fi
    mv "$OLD" "$NEW"
    ln -s re-v1 "$OLD"
    echo "   $OLD -> $NEW (the old name stays as a symlink)"
    for d in $(states); do move_state "$d"; done
    autostart gits-unix re-v1
    echo "done. Start the shell with: qs -c re-v1"
    echo "The login-screen entries and the pacman hook name the checkout's path: run install.sh again to stage them anew."
    ;;
rollback)
    [ -L "$OLD" ] && [ -d "$NEW" ] && [ ! -L "$NEW" ] || { echo "nothing to roll back"; exit 1; }
    if running; then echo "!! a shell runs from the checkout: stop it first (qs -c re-v1 kill)"; exit 1; fi
    rm "$OLD"
    mv "$NEW" "$OLD"
    for d in $(states); do restore_state "$d"; done
    autostart re-v1 gits-unix
    echo "rolled back: $OLD"
    ;;
*) echo "usage: $0 [run|rollback]" >&2; exit 2 ;;
esac
