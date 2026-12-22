#!/bin/sh
# Exercise the editor against a real clangd and a private selection sink.
set -eu
cd "$(dirname "$0")/.."
# Weles is a project of its own (scripts/vendor-weles.sh): the source the build takes, the project beside the checkout
# or the copy in vendor/weles
w=${WELES_SRC:-}
[ -n "$w" ] || { if [ -f "$HOME/Projects/weles/src/weles.cpp" ]; then w="$HOME/Projects/weles"; else w=vendor/weles; fi; }
command -v clangd >/dev/null || { echo "test_weles requires clangd" >&2; exit 77; }
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
export QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=basic HOME="$d" XDG_RUNTIME_DIR="$d"
export XDG_CONFIG_HOME="$d/config" XDG_STATE_HOME="$d/state" XDG_DATA_HOME="$d/data" XDG_CACHE_HOME="$d/cache"
export DBUS_SESSION_BUS_ADDRESS=unix:path="$d/bus" QT_FORCE_STDERR_LOGGING=1
term=
if pkg-config --atleast-version=0.3 vterm; then
    term="-DWELES_VTERM $(pkg-config --cflags --libs vterm) -lutil"
fi
if [ -f /usr/include/KF6/KSyntaxHighlighting/KSyntaxHighlighting/Repository ]; then
    term="$term -DWELES_SYNTAX -I/usr/include/KF6/KSyntaxHighlighting -lKF6SyntaxHighlighting"
fi
# the desktop's build: STYX, the ZORIA menu and windows as files (weles-plain leaves them out)
if pkg-config --exists fuse3; then
    term="$term -DWELES_ZORIA -Itools/fs $(pkg-config --cflags --libs fuse3) -pthread"
fi
export SHELL=/bin/sh
# shellcheck disable=SC2046,SC2086
"${CXX:-c++}" -std=c++17 -fPIC "$w/tests/weles.cpp" -o "$d/test-weles" $(pkg-config --cflags --libs Qt6Widgets Qt6Network Qt6Test) $term
# three at once, each with its own settings: the editor, what is there for learning it, and a whole project's changes
timeout 45s "$d/test-weles" --learn &
learn=$!
timeout 45s "$d/test-weles" --project &
project=$!
rc=0
timeout 45s "$d/test-weles" || rc=$?
wait "$learn" || rc=$?
wait "$project" || rc=$?
exit "$rc"
