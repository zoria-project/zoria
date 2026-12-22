#!/bin/sh
# build.sh — TRAWL, a web browser (Qt 6 WebEngine):
#   ./build.sh [OUT]     writes OUT/trawl (default: ./bin)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out="${1:-$here/bin}"
mkdir -p "$out"
mods="Qt6WebEngineWidgets Qt6Network Qt6Sql Qt6DBus libgcrypt"
pkg-config --exists $mods || { echo "build.sh: TRAWL needs $mods (pkg-config): on Arch, pacman -S --needed qt6-webengine" >&2; exit 1; }
# shellcheck disable=SC2046
${CXX:-c++} -std=c++17 -O2 -fPIC -Wall -Wextra ${CXXFLAGS:-} $(pkg-config --cflags $mods) "$here/src/trawl.cpp" \
    $(pkg-config --libs $mods) ${LDFLAGS:-} -o "$out/trawl.$$.tmp"
mv -f "$out/trawl.$$.tmp" "$out/trawl"
