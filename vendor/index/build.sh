#!/bin/sh
# build.sh — INDEX, the file manager (Qt 6 Widgets):
#   ./build.sh [OUT]     writes OUT/index (default: ./bin)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out="${1:-$here/bin}"
mkdir -p "$out"
mods="Qt6Widgets"
pkg-config --exists $mods || { echo "build.sh: INDEX needs $mods (pkg-config): on Arch, pacman -S --needed qt6-base" >&2; exit 1; }
# shellcheck disable=SC2046
${CXX:-c++} -std=c++17 -O2 -fPIC -Wall -Wextra ${CXXFLAGS:-} $(pkg-config --cflags $mods) "$here/src/index.cpp" \
    $(pkg-config --libs $mods) ${LDFLAGS:-} -o "$out/index.$$.tmp"
mv -f "$out/index.$$.tmp" "$out/index"
