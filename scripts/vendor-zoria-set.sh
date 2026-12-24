#!/bin/sh
# vendor-zoria-set.sh — bring this repository's copy of the ZORIA set up to date. The set, wallpapers that programs drew, is a
# project of its own (~/Projects/zoria-set, or where ZORIA_SET_SRC says; github.com/zoria-project/zoria-set); SCRIM shows
# it here from wallpapers/: the pictures of the project's last commit, with that commit's name in .revision. Left out:
# desktops/ (they are this repository's own assets/wallpapers), the programs that draw them, the README.
# Nothing in wallpapers/ is edited by hand: change the project, commit there, run this.
#   vendor-zoria-set.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${ZORIA_SET_SRC:-$HOME/Projects/zoria-set}
[ -d "$src/.git" ] || { echo "vendor-zoria-set.sh: no ZORIA set at $src (set ZORIA_SET_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/wallpapers/.revision" 2>/dev/null)" = "$rev" ] && { echo "wallpapers/ is $rev"; exit 0; }
    echo "wallpapers/ is not the project's last commit ($rev): run scripts/vendor-zoria-set.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.zoria-set.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.zoria-set.XXXXXX"; })
git -C "$src" archive HEAD LICENSE abstract outside presets | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.zoria-set.old.$$"
[ -d "$root/wallpapers" ] && mv "$root/wallpapers" "$old"
mv "$tmp" "$root/wallpapers"
[ -d "$old" ] && { find "$old" -depth -delete; }
echo "wallpapers/ is now $rev"
