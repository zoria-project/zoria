#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
"${CXX:-c++}" -std=c++17 tests/zoria_events.cpp $(pkg-config --cflags --libs fuse3) -pthread -o "$d/test"
HOME="$d" timeout 15 "$d/test"
