#!/bin/sh
# build-helper.sh [--if-stale] [OUT_DIR] — ZORIA's own program (tools/helper, C++17, the standard library only) into
# OUT_DIR/zoria-helper; OUT_DIR is the checkout's bin/ unless given (the package builds it into its own tree).
# Each source is compiled on its own and only again when it (or a header) changed; --if-stale does nothing at all
# when the program is newer than every source (the session start runs it so).
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
stale=0
[ "${1:-}" = "--if-stale" ] && { stale=1; shift; }
out="${1:-$root/bin}"
src="$root/tools/helper"
if [ "$stale" = 1 ] && [ -x "$out/zoria-helper" ]; then
    newer=$(find "$src" "$root/tools/fs/plumber.hpp" -newer "$out/zoria-helper" \( -name '*.cpp' -o -name '*.hpp' \) | head -n 1)
    [ -z "$newer" ] && exit 0
fi
mkdir -p "$out"
# each checkout has its own: only times are compared, so one built from another checkout would pass for this one's
objs="${ZORIA_HELPER_OBJ:-${XDG_CACHE_HOME:-$HOME/.cache}/zoria/helper-build/$(printf %s "$src" | cksum | cut -d' ' -f1)}"
mkdir -p "$objs" 2>/dev/null || objs=$(mktemp -d "${TMPDIR:-/tmp}/zoria-helper.XXXXXX")
cxx=${CXX:-c++}
flags="-std=c++17 -Os -Wall -Wextra -Wno-unused-parameter ${CXXFLAGS:-}"
newest_header=$(ls -t "$src"/*.hpp "$src"/*/*.hpp "$root/tools/fs/plumber.hpp" 2>/dev/null | head -n 1)
# ZORIA_BUILD_PROGRESS=1 (install.sh): say which file is being compiled, and how far it is, on stderr
total=0; for c in "$src"/*.cpp "$src"/*/*.cpp; do [ -f "$c" ] && total=$((total + 1)); done
list=""; n=0
for c in "$src"/*.cpp "$src"/*/*.cpp; do
    [ -f "$c" ] || continue
    n=$((n + 1))
    o="$objs/$(basename "$(dirname "$c")")-$(basename "$c" .cpp).o"
    if [ ! -f "$o" ] || [ "$c" -nt "$o" ] || [ "$newest_header" -nt "$o" ]; then
        [ -z "${ZORIA_BUILD_PROGRESS:-}" ] || printf '  [%2d/%d] %s\n' "$n" "$total" "${c#"$src"/}" >&2
        # shellcheck disable=SC2086
        "$cxx" $flags -c "$c" -o "$o"
    fi
    list="$list $o"
done
[ -z "${ZORIA_BUILD_PROGRESS:-}" ] || printf '  [link ] zoria-helper\n' >&2
# shellcheck disable=SC2086
"$cxx" $list -pthread ${LDFLAGS:-} -o "$out/zoria-helper.tmp"
mv -f "$out/zoria-helper.tmp" "$out/zoria-helper"
