#!/bin/sh
# build.sh — SHELLAC (Qt 6 Widgets, D-Bus and Network; libmpv plays, ffmpeg's libavformat reads the tags):
#   ./build.sh [OUT]     writes OUT/shellac (default: ./bin)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out="${1:-$here/bin}"
mkdir -p "$out"
mods="Qt6Widgets Qt6DBus Qt6Network mpv libavformat libavcodec libavutil"
pkg-config --exists $mods || { echo "build.sh: SHELLAC needs $mods (pkg-config): on Arch, pacman -S --needed qt6-base mpv ffmpeg" >&2; exit 1; }
# the icon goes into the program itself, so its windows wear it even where no icon was installed
gen=$(mktemp -d)
{ printf 'static const char SHELLAC_ICON_SVG[] = R"SHELLACSVG('; cat "$here/packaging/shellac.svg"; printf ')SHELLACSVG";\n'; } > "$gen/icon.gen.hpp"
trap 'rm -f "$gen/icon.gen.hpp"; rmdir "$gen" 2>/dev/null || true' EXIT
# shellcheck disable=SC2046
${CXX:-c++} -std=c++17 -O2 -fPIC -Wall -Wextra ${CXXFLAGS:-} -I"$gen" $(pkg-config --cflags $mods) "$here/src/shellac.cpp" \
    $(pkg-config --libs $mods) ${LDFLAGS:-} -o "$out/shellac.$$.tmp"
mv -f "$out/shellac.$$.tmp" "$out/shellac"
