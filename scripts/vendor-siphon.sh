#!/bin/sh
# vendor-siphon.sh — bring this repository's copy of SIPHON up to date. SIPHON, the downloader, is a project of its
# own (~/Projects/siphon, or where SIPHON_SRC says); ZORIA ships it as one of its applications. A checkout that has
# the project beside it builds from the project itself (scripts/build-apps.sh); a package, or a machine that has only
# ZORIA, builds from the copy kept here: vendor/siphon, exactly what the project's last commit holds, with that
# commit's name in vendor/siphon/.revision. Nothing in vendor/siphon is edited by hand: change the project, commit
# there, run this.
#   vendor-siphon.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${SIPHON_SRC:-$HOME/Projects/siphon}
[ -d "$src/.git" ] || { echo "vendor-siphon.sh: no SIPHON project at $src (set SIPHON_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/siphon/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/siphon is $rev"; exit 0; }
    echo "vendor/siphon is not the project's last commit ($rev): run scripts/vendor-siphon.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.siphon.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.siphon.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.siphon.old.$$"
[ -d "$root/vendor/siphon" ] && mv "$root/vendor/siphon" "$old"
mv "$tmp" "$root/vendor/siphon"
[ -d "$old" ] && { find "$old" -depth -delete; }
echo "vendor/siphon is now $rev"
