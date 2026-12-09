#!/bin/sh
# build-fs.sh [--if-stale] [OUT_DIR] — build zaiacfs (tools/fs, C++17 + libfuse3): Plan 9 Desktop Filesystem,
# Object Plumber and Linux Namespaces runner into OUT_DIR/zaiacfs.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
stale=0
[ "${1:-}" = "--if-stale" ] && { stale=1; shift; }
out="${1:-$root/bin}"
src="$root/tools/fs"
mkdir -p "$out"
if [ "$stale" = 1 ] && [ -x "$out/zaiacfs" ]; then
    newer=$(find "$src" "$root/tools/helper/json.hpp" -newer "$out/zaiacfs" \( -name '*.cpp' -o -name '*.hpp' \) 2>/dev/null | head -n 1)
    [ -z "$newer" ] && exit 0
fi
pkg-config --exists fuse3 || { echo "build-fs.sh: needs fuse3 (sudo pacman -S --needed fuse3)" >&2; exit 1; }
cxx=${CXX:-c++}
# shellcheck disable=SC2046
"$cxx" -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter ${CXXFLAGS:-} \
    $(pkg-config --cflags fuse3) \
    "$src/zaiacfs.cpp" \
    $(pkg-config --libs fuse3) -pthread ${LDFLAGS:-} \
    -o "$out/zaiacfs.$$.tmp"
mv -f "$out/zaiacfs.$$.tmp" "$out/zaiacfs"
