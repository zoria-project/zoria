#!/bin/sh
# vendor-lacquer.sh — bring this repository's copy of LACQUER up to date. LACQUER, the music player, is a project of its
# own (~/Projects/lacquer, or where LACQUER_SRC says); ZORIA ships it as one of its applications. A checkout that has
# the project beside it builds from the project itself (scripts/build-apps.sh); a package, or a machine that has only
# ZORIA, builds from the copy kept here: vendor/lacquer, exactly what the project's last commit holds, with that
# commit's name in vendor/lacquer/.revision. Nothing in vendor/lacquer is edited by hand: change the project, commit
# there, run this.
#   vendor-lacquer.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${LACQUER_SRC:-$HOME/Projects/lacquer}
[ -d "$src/.git" ] || { echo "vendor-lacquer.sh: no LACQUER project at $src (set LACQUER_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/lacquer/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/lacquer is $rev"; exit 0; }
    echo "vendor/lacquer is not the project's last commit ($rev): run scripts/vendor-lacquer.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.lacquer.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.lacquer.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.lacquer.old.$$"
[ -d "$root/vendor/lacquer" ] && mv "$root/vendor/lacquer" "$old"
mv "$tmp" "$root/vendor/lacquer"
[ -d "$old" ] && { find "$old" -depth -delete; }
# the icon the menu entry names is installed from ZORIA's own set of icons: the same picture
cp "$root/vendor/lacquer/packaging/lacquer.svg" "$root/assets/app-icons/lacquer.svg"
echo "vendor/lacquer is now $rev"
