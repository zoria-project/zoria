#!/bin/sh
# Weles's Vi mode, without a window: the project's tests/weles_vi.cpp against its src/weles_vi.hpp.
set -eu
cd "$(dirname "$0")/.."
# Weles is a project of its own (scripts/vendor-weles.sh): the source the build takes, the project beside the checkout
# or the copy in vendor/weles
w=${WELES_SRC:-}
[ -n "$w" ] || { if [ -f "$HOME/Projects/weles/src/weles.cpp" ]; then w="$HOME/Projects/weles"; else w=vendor/weles; fi; }
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
export QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=basic XDG_RUNTIME_DIR="$d"
# shellcheck disable=SC2046
"${CXX:-c++}" -std=c++17 -fPIC "$w/tests/weles_vi.cpp" -o "$d/test-weles-vi" $(pkg-config --cflags --libs Qt6Widgets)
timeout 30s "$d/test-weles-vi"
