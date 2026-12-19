#!/bin/sh
# vendor-trawl.sh — bring this repository's copy of TRAWL up to date. TRAWL, the web browser, is a project of its own
# since 2026-12-19 (~/Projects/trawl, or where TRAWL_SRC says; github.com/zoria-project/trawl); ZORIA ships it as its web
# browser (zoria-dragnet). A checkout that has the project beside it builds from the project itself (scripts/build-apps.sh); a package,
# or a machine that has only ZORIA, builds from the copy kept here: vendor/trawl, exactly what the project's last
# commit holds, with that commit's name in vendor/trawl/.revision. Nothing in vendor/trawl is edited by hand: change
# the project, commit there, run this.
#   vendor-trawl.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${TRAWL_SRC:-$HOME/Projects/trawl}
[ -d "$src/.git" ] || { echo "vendor-trawl.sh: no TRAWL project at $src (set TRAWL_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/trawl/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/trawl is $rev"; exit 0; }
    echo "vendor/trawl is not the project's last commit ($rev): run scripts/vendor-trawl.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.trawl.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.trawl.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.trawl.old.$$"
[ -d "$root/vendor/trawl" ] && mv "$root/vendor/trawl" "$old"
mv "$tmp" "$root/vendor/trawl"
[ -d "$old" ] && { find "$old" -depth -delete; }
echo "vendor/trawl is now $rev"
