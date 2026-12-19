#!/bin/sh
# build.sh — Weles, the text and code editor (Qt 6 Widgets and Network, ncurses for the terminal dashboard):
#   ./build.sh [OUT]     writes OUT/weles (default: ./bin)
# With libvterm 0.3 it has a real terminal panel; with KSyntaxHighlighting (KF6) it highlights with KDE's definitions.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out="${1:-$here/bin}"
mkdir -p "$out"
mods="Qt6Widgets Qt6Network ncursesw"
pkg-config --exists $mods || { echo "build.sh: Weles needs $mods (pkg-config): on Arch, pacman -S --needed qt6-base ncurses" >&2; exit 1; }
extra=
libs=
if pkg-config --atleast-version=0.3 vterm; then
    extra="$extra -DWELES_VTERM $(pkg-config --cflags vterm)"; libs="$libs $(pkg-config --libs vterm) -lutil"
fi
if [ -f /usr/include/KF6/KSyntaxHighlighting/KSyntaxHighlighting/Repository ]; then
    extra="$extra -DWELES_SYNTAX -I/usr/include/KF6/KSyntaxHighlighting"; libs="$libs -lKF6SyntaxHighlighting"
fi
# shellcheck disable=SC2046,SC2086
${CXX:-c++} -std=c++17 -O2 -fPIC -Wall -Wextra ${CXXFLAGS:-} $extra $(pkg-config --cflags $mods) "$here/src/weles.cpp" \
    $(pkg-config --libs $mods) $libs ${LDFLAGS:-} -o "$out/weles.$$.tmp"
mv -f "$out/weles.$$.tmp" "$out/weles"
