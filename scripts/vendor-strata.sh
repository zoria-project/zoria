#!/bin/sh
# vendor-strata.sh — bring this repository's copy of STRATA up to date. STRATA, the day journal, is a project of its
# own (~/Projects/strata, or where STRATA_SRC says); ZORIA ships it as one of its applications. A checkout that has
# the project beside it builds from the project itself (scripts/build-apps.sh); a package, or a machine that has only
# ZORIA, builds from the copy kept here: vendor/strata, exactly what the project's last commit holds, with that
# commit's name in vendor/strata/.revision. Nothing in vendor/strata is edited by hand: change the project, commit
# there, run this.
#   vendor-strata.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${STRATA_SRC:-$HOME/Projects/strata}
[ -d "$src/.git" ] || { echo "vendor-strata.sh: no STRATA project at $src (set STRATA_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/strata/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/strata is $rev"; exit 0; }
    echo "vendor/strata is not the project's last commit ($rev): run scripts/vendor-strata.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.strata.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.strata.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.strata.old.$$"
[ -d "$root/vendor/strata" ] && mv "$root/vendor/strata" "$old"
mv "$tmp" "$root/vendor/strata"
[ -d "$old" ] && { find "$old" -depth -delete; }
echo "vendor/strata is now $rev"
