#!/bin/sh
# vendor-nox.sh — bring this repository's copy of NOX up to date. NOX, the local agent, is a project of its
# own (~/Projects/nox, or where NOX_SRC says); ZORIA ships it as one of its applications. A checkout that has
# the project beside it builds from the project itself (scripts/build-apps.sh); a package, or a machine that has only
# ZORIA, builds from the copy kept here: vendor/nox, exactly what the project's last commit holds, with that
# commit's name in vendor/nox/.revision. Nothing in vendor/nox is edited by hand: change the project, commit
# there, run this.
#   vendor-nox.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${NOX_SRC:-$HOME/Projects/nox}
[ -d "$src/.git" ] || { echo "vendor-nox.sh: no NOX project at $src (set NOX_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/nox/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/nox is $rev"; exit 0; }
    echo "vendor/nox is not the project's last commit ($rev): run scripts/vendor-nox.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.nox.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.nox.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.nox.old.$$"
[ -d "$root/vendor/nox" ] && mv "$root/vendor/nox" "$old"
mv "$tmp" "$root/vendor/nox"
[ -d "$old" ] && { find "$old" -depth -delete; }
echo "vendor/nox is now $rev"
