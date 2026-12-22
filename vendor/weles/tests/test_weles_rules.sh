#!/bin/sh
# The words for errors, the writing conventions, changed places and replacing in files, checked without a window.
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
# shellcheck disable=SC2046
"${CXX:-c++}" -std=c++17 -fPIC tests/weles_rules.cpp -o "$d/rules" $(pkg-config --cflags --libs Qt6Widgets)
QT_FORCE_STDERR_LOGGING=1 timeout 30s "$d/rules"
