#!/bin/sh
# vendor-wpenguins.sh — bring this repository's copy of WPenguins up to date. WPenguins, penguins on the windows, is a project of its
# own (~/Projects/wpenguins, or where WPENGUINS_SRC says); ZORIA ships it as one of its applications. A checkout that has
# the project beside it builds from the project itself (scripts/build-apps.sh); a package, or a machine that has only
# ZORIA, builds from the copy kept here: vendor/wpenguins, exactly what the project's last commit holds, with that
# commit's name in vendor/wpenguins/.revision. Nothing in vendor/wpenguins is edited by hand: change the project, commit
# there, run this.
#   vendor-wpenguins.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${WPENGUINS_SRC:-$HOME/Projects/wpenguins}
[ -d "$src/.git" ] || { echo "vendor-wpenguins.sh: no WPenguins project at $src (set WPENGUINS_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/wpenguins/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/wpenguins is $rev"; exit 0; }
    echo "vendor/wpenguins is not the project's last commit ($rev): run scripts/vendor-wpenguins.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.wpenguins.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.wpenguins.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.wpenguins.old.$$"
[ -d "$root/vendor/wpenguins" ] && mv "$root/vendor/wpenguins" "$old"
mv "$tmp" "$root/vendor/wpenguins"
[ -d "$old" ] && { find "$old" -depth -delete; }
echo "vendor/wpenguins is now $rev"
