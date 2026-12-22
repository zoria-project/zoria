#!/bin/sh
# vendor-locket.sh — bring this repository's copy of LOCKET up to date. LOCKET, the password manager, is a project of its
# own (~/Projects/locket, or where LOCKET_SRC says); ZORIA ships it as one of its applications. A checkout that has
# the project beside it builds from the project itself (scripts/build-apps.sh); a package, or a machine that has only
# ZORIA, builds from the copy kept here: vendor/locket, exactly what the project's last commit holds, with that
# commit's name in vendor/locket/.revision. Nothing in vendor/locket is edited by hand: change the project, commit
# there, run this.
#   vendor-locket.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${LOCKET_SRC:-$HOME/Projects/locket}
[ -d "$src/.git" ] || { echo "vendor-locket.sh: no LOCKET project at $src (set LOCKET_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/locket/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/locket is $rev"; exit 0; }
    echo "vendor/locket is not the project's last commit ($rev): run scripts/vendor-locket.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.locket.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.locket.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.locket.old.$$"
[ -d "$root/vendor/locket" ] && mv "$root/vendor/locket" "$old"
mv "$tmp" "$root/vendor/locket"
[ -d "$old" ] && { find "$old" -depth -delete; }
# the icon the menu entry names is installed from ZORIA's own set of icons: the same picture
cp "$root/vendor/locket/packaging/locket.svg" "$root/assets/app-icons/locket.svg"
echo "vendor/locket is now $rev"
