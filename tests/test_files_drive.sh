#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
sh scripts/build-fs.sh --if-stale
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
export HOME="$d" XDG_CONFIG_HOME="$d/config" XDG_RUNTIME_DIR="$d"
export QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=basic
# shellcheck disable=SC2046
"${CXX:-c++}" -std=c++17 -fPIC tests/files_drive.cpp -o "$d/drive" $(pkg-config --cflags --libs Qt6Widgets Qt6Test)
timeout 20s "$d/drive"
