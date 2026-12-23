#!/bin/sh
# vendor-scrim.sh — bring this repository's copy of SCRIM up to date. SCRIM, the wallpapers, is a project of its
# own (~/Projects/scrim, or where SCRIM_SRC says); ZORIA ships it as one of its applications. A checkout that has
# the project beside it builds from the project itself (scripts/build-apps.sh); a package, or a machine that has only
# ZORIA, builds from the copy kept here: vendor/scrim, exactly what the project's last commit holds, with that
# commit's name in vendor/scrim/.revision. Nothing in vendor/scrim is edited by hand: change the project, commit
# there, run this.
#   vendor-scrim.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${SCRIM_SRC:-$HOME/Projects/scrim}
[ -d "$src/.git" ] || { echo "vendor-scrim.sh: no SCRIM project at $src (set SCRIM_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/scrim/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/scrim is $rev"; exit 0; }
    echo "vendor/scrim is not the project's last commit ($rev): run scripts/vendor-scrim.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.scrim.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.scrim.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.scrim.old.$$"
[ -d "$root/vendor/scrim" ] && mv "$root/vendor/scrim" "$old"
mv "$tmp" "$root/vendor/scrim"
[ -d "$old" ] && { find "$old" -depth -delete; }
echo "vendor/scrim is now $rev"
