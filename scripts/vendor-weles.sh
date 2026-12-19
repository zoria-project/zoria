#!/bin/sh
# vendor-weles.sh — bring this repository's copy of Weles up to date. Weles, the code editor, is a project of its own
# since 2026-12-19 (~/Projects/weles, or where WELES_SRC says; github.com/zoria-project/weles); ZORIA ships it as its
# editor. A checkout that has the project beside it builds from the project itself (scripts/build-apps.sh); a package,
# or a machine that has only ZORIA, builds from the copy kept here: vendor/weles, exactly what the project's last
# commit holds, with that commit's name in vendor/weles/.revision. Nothing in vendor/weles is edited by hand: change
# the project, commit there, run this.
#   vendor-weles.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${WELES_SRC:-$HOME/Projects/weles}
[ -d "$src/.git" ] || { echo "vendor-weles.sh: no Weles project at $src (set WELES_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/weles/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/weles is $rev"; exit 0; }
    echo "vendor/weles is not the project's last commit ($rev): run scripts/vendor-weles.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.weles.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.weles.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.weles.old.$$"
[ -d "$root/vendor/weles" ] && mv "$root/vendor/weles" "$old"
mv "$tmp" "$root/vendor/weles"
[ -d "$old" ] && { find "$old" -depth -delete; }
echo "vendor/weles is now $rev"
