#!/bin/sh
# Weles's Vi mode, without a window: tests/weles_vi.cpp against tools/apps/weles_vi.hpp.
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
export QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=basic XDG_RUNTIME_DIR="$d"
# shellcheck disable=SC2046
"${CXX:-c++}" -std=c++17 -fPIC tests/weles_vi.cpp -o "$d/test-weles-vi" $(pkg-config --cflags --libs Qt6Widgets)
timeout 30s "$d/test-weles-vi"
