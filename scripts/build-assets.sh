#!/bin/sh
# build-assets.sh — build bin/revish-assets (tools/assets, C++ with QtGui's PNG writer): the tool that draws ReviSH's own
# wallpapers, cursors and pixel icons (assets/). Only needed to change or redraw them; the pictures are in the tree.
#
#   build-assets.sh [--if-stale] [OUT_DIR]     --if-stale: only when a source file is newer than the program
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
stale=0
[ "${1:-}" = --if-stale ] && { stale=1; shift; }
out="${1:-$root/bin}"
src="$root/tools/assets"
if [ "$stale" = 1 ] && [ -x "$out/revish-assets" ]; then
    newer=$(find "$src" "$root/tools/imaging/resample.hpp" -newer "$out/revish-assets" \( -name '*.cpp' -o -name '*.hpp' \) | head -n 1)
    [ -z "$newer" ] && exit 0
fi
command -v pkg-config >/dev/null 2>&1 && pkg-config --exists Qt6Gui || { echo "build-assets.sh: Qt6Gui (pkg-config) not found" >&2; exit 1; }
mkdir -p "$out"
cxx=${CXX:-c++}
# -ffp-contract=off: no fused multiply-add, so every float step rounds where Pillow's and Python's do
# shellcheck disable=SC2046
"$cxx" -std=c++17 -O2 -fPIC -ffp-contract=off -Wall -Wextra ${CXXFLAGS:-} $(pkg-config --cflags Qt6Gui) "$src"/assets.cpp \
    $(pkg-config --libs Qt6Gui) ${LDFLAGS:-} -o "$out/revish-assets.$$.tmp"
mv -f "$out/revish-assets.$$.tmp" "$out/revish-assets"
