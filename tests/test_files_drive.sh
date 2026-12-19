#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
# INDEX is a project of its own (scripts/vendor-index.sh): the source the build takes
i=${INDEX_SRC:-}
[ -n "$i" ] || { if [ -f "$HOME/Projects/index/src/index.cpp" ]; then i="$HOME/Projects/index"; else i=vendor/index; fi; }
sh scripts/build-fs.sh --if-stale
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
export HOME="$d" XDG_CONFIG_HOME="$d/config" XDG_RUNTIME_DIR="$d"
export QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=basic
# shellcheck disable=SC2046
"${CXX:-c++}" -std=c++17 -fPIC -DINDEX_ZORIA -I"$i/src" tests/files_drive.cpp -o "$d/drive" $(pkg-config --cflags --libs Qt6Widgets Qt6Test)
timeout 20s "$d/drive"
