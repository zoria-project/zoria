#!/bin/sh
# vendor-zoria-set.sh — bring this repository's copy of the ZORIA set up to date. The set, wallpapers that programs drew, is a
# project of its own (~/Projects/zoria-set, or where ZORIA_SET_SRC says; github.com/zoria-project/zoria-set); SCRIM shows
# it here from vendor/zoria-set: the pictures of the project's last commit, with that commit's name in .revision. Left out:
# desktops/ (they are this repository's own assets/wallpapers), the programs that draw them, the README's sheet.
# Nothing in vendor/zoria-set is edited by hand: change the project, commit there, run this.
#   vendor-zoria-set.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${ZORIA_SET_SRC:-$HOME/Projects/zoria-set}
[ -d "$src/.git" ] || { echo "vendor-zoria-set.sh: no ZORIA set at $src (set ZORIA_SET_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/zoria-set/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/zoria-set is $rev"; exit 0; }
    echo "vendor/zoria-set is not the project's last commit ($rev): run scripts/vendor-zoria-set.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.zoria-set.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.zoria-set.XXXXXX"; })
git -C "$src" archive HEAD LICENSE README.md abstract outside presets | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.zoria-set.old.$$"
[ -d "$root/vendor/zoria-set" ] && mv "$root/vendor/zoria-set" "$old"
mv "$tmp" "$root/vendor/zoria-set"
[ -d "$old" ] && { find "$old" -depth -delete; }
echo "vendor/zoria-set is now $rev"
