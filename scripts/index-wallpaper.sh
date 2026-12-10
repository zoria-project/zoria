#!/bin/sh
# index-wallpaper.sh — "Set as Wallpaper" in INDEX, the file manager (ROADMAP 40). INDEX has already made the picture fit
# the screen (a cropped copy when its proportions differ; the original is never changed); this only hands the path
# over. The shell sets it when it answers (its own Wallpaper service, so the picker and the palette follow); with no
# shell running, wallpaper.sh sets it the way the shell would have.
#
#   index-wallpaper.sh PATH
set -u
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
[ $# -eq 1 ] && [ -f "$1" ] || { echo "usage: index-wallpaper.sh PICTURE" >&2; exit 2; }
# qs ipc splits an argument at commas: INDEX never passes a path with one (it sets a copy under another name instead)
case $1 in *,*) echo "error: a path with a comma cannot be handed to the shell"; exit 1 ;; esac
if qs -p "$root" ipc call wall set "$1" >/dev/null 2>&1; then echo "Wallpaper set: $(basename -- "$1")"; exit 0; fi
if sh "$root/scripts/wallpaper.sh" set "$1" >/dev/null 2>&1; then echo "Wallpaper set: $(basename -- "$1")"; exit 0; fi
echo "error: the wallpaper could not be set"
exit 1
