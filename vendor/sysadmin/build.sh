#!/bin/sh
# build.sh [FOLDER] — builds SYSADMIN (Qt 6 Widgets and libvterm) into the folder given, bin/ beside this file otherwise.
# MAIN=tests/drive.cpp NAME=drive builds the window's test instead.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=${1:-$here/bin}
mkdir -p "$out"
main=${MAIN:-src/sysadmin.cpp}
name=${NAME:-$(basename "$main" .cpp)}
mods="Qt6Widgets Qt6DBus Qt6Svg vterm"
case $main in tests/*) mods="$mods Qt6Test Qt6Network" ;; esac
pkg-config --exists $mods || { echo "build.sh: SYSADMIN needs $mods (pkg-config): on Arch, pacman -S --needed qt6-base qt6-svg libvterm" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
"$(pkg-config --variable=libexecdir Qt6Core)/moc" "$here/src/sysadmin.cpp" -o "$work/sysadmin.moc"
icon=
[ ! -f "$here/packaging/sysadmin.svg" ] || { icon=-DSYSADMIN_ICON; { printf 'static const char SYSADMIN_ICON_SVG[] = R"ICONSVG('; cat "$here/packaging/sysadmin.svg"; printf ')ICONSVG";\n'; } > "$work/icon.gen.hpp"; }
# shellcheck disable=SC2046,SC2086
${CXX:-g++} -std=c++20 ${OPT:--O2} -fPIC -Wall -Wextra ${CXXFLAGS:-} $icon $(pkg-config --cflags $mods) -I"$here/src" -I"$work" "$here/$main" -o "$out/.$name.new" ${LDFLAGS:-} $(pkg-config --libs $mods) -lutil
mv -f "$out/.$name.new" "$out/$name"
echo "$out/$name"
