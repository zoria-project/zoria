#!/bin/sh
# build.sh [FOLDER] — builds SCRIM into the folder given (bin/ beside this file otherwise). MAIN=tests/window.cpp builds the
# window's test instead; NAME=... names the program otherwise.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=${1:-$here/bin}
mkdir -p "$out"
main=${MAIN:-src/scrim.cpp}
base=$(basename "$main" .cpp)
name=${NAME:-$base}
mods="Qt6Widgets Qt6OpenGL Qt6Network Qt6DBus Qt6Svg egl glesv2"
case $main in tests/*) mods="$mods Qt6Test" ;; esac
pkg-config --exists $mods && [ -e /usr/include/LayerShellQt/Window ] || { echo "build.sh: SCRIM needs $mods (pkg-config) and LayerShellQt: on Arch, pacman -S --needed qt6-base qt6-svg libglvnd layer-shell-qt" >&2; exit 1; }
tools=$(pkg-config --variable=libexecdir Qt6Core)
work=$(mktemp -d)
trap 'rm -f "$work/moc.inc" "$work/all.cpp"; rmdir "$work" 2>/dev/null || true' EXIT
"$tools/moc" "$here/$main" -o "$work/moc.inc" 2>/dev/null || : > "$work/moc.inc"
{ echo "#include \"$here/$main\""; [ ! -s "$work/moc.inc" ] || sed "/#include \".*$base.cpp\"/d" "$work/moc.inc"; } > "$work/all.cpp"
# shellcheck disable=SC2046,SC2086
${CXX:-g++} -std=c++20 -O2 -fPIC -Wall -Wextra ${CXXFLAGS:-} $(pkg-config --cflags $mods) -I"$here/src" "$work/all.cpp" -o "$out/.$name.new" ${LDFLAGS:-} $(pkg-config --libs $mods) -lLayerShellQtInterface
mv -f "$out/.$name.new" "$out/$name"
echo "$out/$name"
