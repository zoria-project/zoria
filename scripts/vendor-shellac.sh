#!/bin/sh
# vendor-shellac.sh — bring this repository's copy of SHELLAC up to date. SHELLAC, the music player, is a project of its
# own (~/Projects/shellac, or where SHELLAC_SRC says); ReviSH ships it as one of its applications. A checkout that has
# the project beside it builds from the project itself (scripts/build-apps.sh); a package, or a machine that has only
# ReviSH, builds from the copy kept here: vendor/shellac, exactly what the project's last commit holds, with that
# commit's name in vendor/shellac/.revision. Nothing in vendor/shellac is edited by hand: change the project, commit
# there, run this.
#   vendor-shellac.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${SHELLAC_SRC:-$HOME/Projects/shellac}
[ -d "$src/.git" ] || { echo "vendor-shellac.sh: no SHELLAC project at $src (set SHELLAC_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/shellac/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/shellac is $rev"; exit 0; }
    echo "vendor/shellac is not the project's last commit ($rev): run scripts/vendor-shellac.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.shellac.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.shellac.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.shellac.old.$$"
[ -d "$root/vendor/shellac" ] && mv "$root/vendor/shellac" "$old"
mv "$tmp" "$root/vendor/shellac"
[ -d "$old" ] && { find "$old" -depth -delete; }
# the icon the menu entry names is installed from ReviSH's own set of icons: the same picture
cp "$root/vendor/shellac/packaging/shellac.svg" "$root/assets/app-icons/shellac.svg"
echo "vendor/shellac is now $rev"
