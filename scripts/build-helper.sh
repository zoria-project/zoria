#!/bin/sh
# build-helper.sh [--if-stale] [OUT_DIR] — ReviSH's own program (tools/helper, C++17, the standard library only) into
# OUT_DIR/revish-helper; OUT_DIR is the checkout's bin/ unless given (the package builds it into its own tree).
# Each source is compiled on its own and only again when it (or a header) changed; --if-stale does nothing at all
# when the program is newer than every source (the session start runs it so).
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
stale=0
[ "${1:-}" = "--if-stale" ] && { stale=1; shift; }
out="${1:-$root/bin}"
src="$root/tools/helper"
if [ "$stale" = 1 ] && [ -x "$out/revish-helper" ]; then
    newer=$(find "$src" -newer "$out/revish-helper" \( -name '*.cpp' -o -name '*.hpp' \) | head -n 1)
    [ -z "$newer" ] && exit 0
fi
mkdir -p "$out"
objs="${REVISH_HELPER_OBJ:-${XDG_CACHE_HOME:-$HOME/.cache}/revish/helper-build}"
mkdir -p "$objs" 2>/dev/null || objs=$(mktemp -d "${TMPDIR:-/tmp}/revish-helper.XXXXXX")
cxx=${CXX:-c++}
flags="-std=c++17 -Os -Wall -Wextra -Wno-unused-parameter ${CXXFLAGS:-}"
newest_header=$(ls -t "$src"/*.hpp "$src"/*/*.hpp 2>/dev/null | head -n 1)
list=""
for c in "$src"/*.cpp "$src"/*/*.cpp; do
    [ -f "$c" ] || continue
    o="$objs/$(basename "$(dirname "$c")")-$(basename "$c" .cpp).o"
    if [ ! -f "$o" ] || [ "$c" -nt "$o" ] || [ "$newest_header" -nt "$o" ]; then
        # shellcheck disable=SC2086
        "$cxx" $flags -c "$c" -o "$o"
    fi
    list="$list $o"
done
# shellcheck disable=SC2086
"$cxx" $list -pthread ${LDFLAGS:-} -o "$out/revish-helper.tmp"
mv -f "$out/revish-helper.tmp" "$out/revish-helper"
