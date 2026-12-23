#!/bin/sh
# vendor-sysadmin.sh — bring this repository's copy of SYSADMIN up to date. SYSADMIN, the admin panel, is a project of its
# own (~/Projects/sysadmin, or where SYSADMIN_SRC says); ZORIA ships it as one of its applications. A checkout that has
# the project beside it builds from the project itself (scripts/build-apps.sh); a package, or a machine that has only
# ZORIA, builds from the copy kept here: vendor/sysadmin, exactly what the project's last commit holds, with that
# commit's name in vendor/sysadmin/.revision. Nothing in vendor/sysadmin is edited by hand: change the project, commit
# there, run this.
#   vendor-sysadmin.sh [--check]     --check: say whether the copy is that commit, change nothing (exit 1 when it is not)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
src=${SYSADMIN_SRC:-$HOME/Projects/sysadmin}
[ -d "$src/.git" ] || { echo "vendor-sysadmin.sh: no SYSADMIN project at $src (set SYSADMIN_SRC)" >&2; exit 2; }
rev=$(git -C "$src" rev-parse HEAD)
if [ "${1:-}" = "--check" ]; then
    [ "$(cat "$root/vendor/sysadmin/.revision" 2>/dev/null)" = "$rev" ] && { echo "vendor/sysadmin is $rev"; exit 0; }
    echo "vendor/sysadmin is not the project's last commit ($rev): run scripts/vendor-sysadmin.sh" >&2
    exit 1
fi
tmp=$(mktemp -d "$root/vendor/.sysadmin.XXXXXX" 2>/dev/null || { mkdir -p "$root/vendor" && mktemp -d "$root/vendor/.sysadmin.XXXXXX"; })
git -C "$src" archive HEAD | tar -x -C "$tmp"
printf '%s\n' "$rev" > "$tmp/.revision"
old="$root/vendor/.sysadmin.old.$$"
[ -d "$root/vendor/sysadmin" ] && mv "$root/vendor/sysadmin" "$old"
mv "$tmp" "$root/vendor/sysadmin"
[ -d "$old" ] && { find "$old" -depth -delete; }
echo "vendor/sysadmin is now $rev"
