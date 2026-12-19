#!/bin/sh
# vendor-index.sh — bring this repository's copy of INDEX up to date. INDEX, the file manager, is a project of its own
# since 2026-12-19 (~/Projects/index, or where INDEX_SRC says; github.com/zoria-project/index); ZORIA ships it as its file
# manager (zoria-files). A checkout that has the project beside it builds from the project itself (scripts/build-apps.sh); a package,
# or a machine that has only ZORIA, builds from the copy kept here: vendor/index, exactly what the project's last
# commit holds, with that commit's name in vendor/index/.revision. Nothing in vendor/index is edited by hand: change
# the project, commit there, run this.
#   vendor-index.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${INDEX_SRC:-$HOME/Projects/index}
[ -d "$src/.git" ] || { echo "vendor-index.sh: no INDEX project at $src (set INDEX_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/index/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/index is $rev"; exit 0; }
    echo "vendor/index is not the project's last commit ($rev): run scripts/vendor-index.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.index.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.index.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.index.old.$$"
[ -d "$root/vendor/index" ] && mv "$root/vendor/index" "$old"
mv "$tmp" "$root/vendor/index"
[ -d "$old" ] && { find "$old" -depth -delete; }
echo "vendor/index is now $rev"
