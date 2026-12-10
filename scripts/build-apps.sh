#!/bin/sh
# build-apps.sh — build ReviSH's own apps (tools/apps, C++ with Qt 6): bin/revish-dragnet (Qt WebEngine), 
# bin/revish-nox (the local agent) and bin/revish-raven (files over the network; both Qt Core and Network), each when its source is there. Qt 6 is ReviSH's toolkit already.
#
#   build-apps.sh [--if-stale] [--only NAME] [OUT_DIR]
#       --if-stale   only an app whose source is newer than its program
#       --only NAME  only that app (scripts/app.sh, before it starts one)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
stale=0
only=
while [ $# -gt 0 ]; do
    case $1 in
        --if-stale) stale=1; shift ;;
        --only) only=$2; shift 2 ;;
        *) break ;;
    esac
done
out="${1:-$root/bin}"
src="$root/tools/apps"
mkdir -p "$out"
cxx=${CXX:-c++}
build() {   # build NAME PKG-CONFIG-MODULES...
    name=$1; shift
    [ -f "$src/$name.cpp" ] || return 0
    [ -z "$only" ] || [ "$only" = "$name" ] || return 0
    if [ "$stale" = 1 ] && [ -x "$out/revish-$name" ]; then
        newer=$(find "$src/$name.cpp" "$src"/*.hpp -newer "$out/revish-$name" 2>/dev/null | head -n 1)
        [ -z "$newer" ] && return 0
    fi
    pkg-config --exists "$@" || { echo "build-apps.sh: $name needs $* (pkg-config)" >&2; return 1; }
    # shellcheck disable=SC2046
    "$cxx" -std=c++17 -O2 -fPIC -Wall -Wextra ${CXXFLAGS:-} $(pkg-config --cflags "$@") "$src/$name.cpp" \
        $(pkg-config --libs "$@") ${LDFLAGS:-} -o "$out/revish-$name.$$.tmp"
    mv -f "$out/revish-$name.$$.tmp" "$out/revish-$name"     # its own temporary name: the session start may build at the same time
}
build dragnet Qt6WebEngineWidgets Qt6Network
build nox Qt6Core Qt6Network
build raven Qt6Core Qt6Network                 # RAVEN, files over the network (ROADMAP 27)
build files Qt6Widgets                         # Native Qt 6 file manager (ROADMAP 40)

# SHELLAC, the music player, is a project of its own (~/Projects/shellac). ReviSH ships it: built from the project when
# it is beside this checkout (or where SHELLAC_SRC says), else from the copy this repository carries (vendor/shellac,
# kept equal to the project's last commit by scripts/vendor-shellac.sh). Here its program is bin/revish-music, so that
# scripts/app.sh music starts it like the others.
build_shellac() {
    [ -z "$only" ] || [ "$only" = music ] || return 0
    s=${SHELLAC_SRC:-}
    if [ -z "$s" ]; then
        if [ -z "${REVISH_PACKAGING:-}" ] && [ -f "$HOME/Projects/shellac/build.sh" ]; then s="$HOME/Projects/shellac"; else s="$root/vendor/shellac"; fi
    fi
    [ -f "$s/build.sh" ] || return 0
    if [ "$stale" = 1 ] && [ -x "$out/revish-music" ]; then
        newer=$(find "$s/src" "$s/build.sh" -newer "$out/revish-music" 2>/dev/null | head -n 1)
        [ -z "$newer" ] && return 0
    fi
    tmp=$(mktemp -d)
    if sh "$s/build.sh" "$tmp"; then mv -f "$tmp/shellac" "$out/revish-music"; rc=0; else rc=1; fi
    rmdir "$tmp" 2>/dev/null || true
    return $rc
}
build_shellac
