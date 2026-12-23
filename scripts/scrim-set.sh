#!/bin/sh
# scrim-set.sh — SCRIM hands over what is to stand behind everything (vendor/scrim, src/library.hpp). The shell sets it with
# its own Wallpaper service, so the picker, the palette, the lock and the login screen follow; with no shell running,
# wallpaper.sh sets the picture (of a living one: its still).
#
#   scrim-set.sh picture FILE [colours]     scrim-set.sh scene FOLDER [colours]     scrim-set.sh now
#   colours: make the shell's palette from it too
set -u
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
call() { qs -p "$root" ipc call wall "$@" 2>/dev/null; }
case ${1:-} in
now) call now || sh "$root/scripts/wallpaper.sh" current; exit 0 ;;
picture) [ -f "${2:-}" ] || { echo "that picture is not there"; exit 1; }; still=$2 ;;
scene) [ -f "${2:-}/scene.json" ] && [ -f "$2/still.png" ] || { echo "that is not a scene"; exit 1; }; still=$2/still.png ;;
*) echo "usage: scrim-set.sh picture FILE | scene FOLDER [colours] | now" >&2; exit 2 ;;
esac
# qs ipc splits an argument at commas: they go in disguise (and the disguise's own sign with them)
hidden=$(printf %s "$2" | sed 's/%/%25/g; s/,/%2C/g')
said=$(call put "$1" "$hidden" "$([ "${3:-}" = colours ] && echo true || echo false)") && [ "$said" = true ] && exit 0
sh "$root/scripts/wallpaper.sh" set "$still" >/dev/null 2>&1 && exit 0
echo "the desktop did not take it"
exit 1
