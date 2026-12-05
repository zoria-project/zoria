#!/bin/sh
# build-imaging.sh — build bin/revish-imaging (tools/imaging, C++ with QtGui's image readers: the wallpaper's colours and
# the mono icon masks). Qt 6 is ReviSH's toolkit already; nothing else is needed.
#
#   build-imaging.sh [--if-stale] [OUT_DIR]     --if-stale: only when a source file is newer than the program
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
stale=0
[ "${1:-}" = --if-stale ] && { stale=1; shift; }
out="${1:-$root/bin}"
src="$root/tools/imaging"
if [ "$stale" = 1 ] && [ -x "$out/revish-imaging" ]; then
    newer=$(find "$src" -newer "$out/revish-imaging" \( -name '*.cpp' -o -name '*.hpp' \) | head -n 1)
    [ -z "$newer" ] && exit 0
fi
command -v pkg-config >/dev/null 2>&1 && pkg-config --exists Qt6Gui || { echo "build-imaging.sh: Qt6Gui (pkg-config) not found" >&2; exit 1; }
mkdir -p "$out"
cxx=${CXX:-c++}
# shellcheck disable=SC2046
"$cxx" -std=c++17 -O2 -fPIC -Wall -Wextra ${CXXFLAGS:-} $(pkg-config --cflags Qt6Gui) "$src"/*.cpp \
    $(pkg-config --libs Qt6Gui) ${LDFLAGS:-} -o "$out/revish-imaging.tmp"
mv -f "$out/revish-imaging.tmp" "$out/revish-imaging"
