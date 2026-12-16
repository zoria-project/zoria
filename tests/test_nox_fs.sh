#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
"${CXX:-c++}" -std=c++17 -fPIC tests/nox_fs.cpp $(pkg-config --cflags --libs Qt6Core Qt6Network) -o "$d/test"
HOME="$d" timeout 15 "$d/test"
