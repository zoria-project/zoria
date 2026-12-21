#!/bin/sh
# The words for errors and the writing conventions, checked without a window.
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
# shellcheck disable=SC2046
"${CXX:-c++}" -std=c++17 -fPIC tests/weles_rules.cpp -o "$d/rules" $(pkg-config --cflags --libs Qt6Core)
QT_FORCE_STDERR_LOGGING=1 timeout 30s "$d/rules"
