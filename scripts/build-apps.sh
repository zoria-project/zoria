#!/bin/sh
# build-apps.sh — build ZORIA's own apps (tools/apps, C++ with Qt 6): bin/zoria-dragnet (Qt WebEngine),
# bin/zoria-raven (files over the network; Qt Core and Network), each when its source is there. Qt 6 is ZORIA's toolkit already.
#
#   build-apps.sh [--if-stale] [--only NAME] [OUT_DIR]
#       --if-stale   only an app whose source is newer than its program
#       --only NAME  only that app (scripts/app.sh, before it starts one)
#       --chosen     not the apps the installer left out (~/.config/zoria/parts-out; the session's build)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
stale=0
only=
chosen=
while [ $# -gt 0 ]; do
    case $1 in
        --if-stale) stale=1; shift ;;
        --only) only=$2; shift 2 ;;
        --chosen) chosen=1; shift ;;
        *) break ;;
    esac
done
[ "$only" != min ] || only=weles      # Weles was MIN until 2026-12-13
out="${1:-$root/bin}"
src="$root/tools/apps"
mkdir -p "$out"
cxx=${CXX:-c++}
# the part an app belongs to (install.sh's Parts page): left out, --chosen does not build it
part_of() { case $1 in dragnet) echo trawl ;; files) echo index ;; music) echo lacquer ;; *) echo "$1" ;; esac; }
left_out() { grep -qx "$(part_of "$1")" "${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}/zoria/parts-out" 2>/dev/null; }
build() {   # build NAME PKG-CONFIG-MODULES...   ($target, when set, names the program instead of zoria-NAME)
    name=$1; shift
    prog=${target:-zoria-$name}
    [ -f "$src/$name.cpp" ] || return 0
    [ -z "$only" ] || [ "$only" = "$name" ] || return 0
    [ -z "$chosen" ] || ! left_out "$name" || return 0
    if [ "$stale" = 1 ] && [ -x "$out/$prog" ]; then
        # Editing Weles must not put an INDEX launch behind a full C++ build.
        newer=
        for dep in "$src/$name.cpp" "$src"/"${name}"_*.hpp "$src/apptheme.hpp"; do
            [ "$dep" -nt "$out/$prog" ] || continue
            if [ "$dep" = "$src/apptheme.hpp" ] && ! grep -q '"apptheme.hpp"' "$src/$name.cpp"; then continue; fi
            newer=1
            break
        done
        if [ "$name" = weles ] && [ "$root/tools/fs/plumber.hpp" -nt "$out/zoria-weles" ]; then newer=1; fi
        [ -z "$newer" ] && return 0
    fi
    pkg-config --exists "$@" || { echo "build-apps.sh: $name needs $* (pkg-config)" >&2; return 1; }
    # shellcheck disable=SC2046
    "$cxx" -std=c++17 -O2 -fPIC -Wall -Wextra ${CXXFLAGS:-} $(pkg-config --cflags "$@") "$src/$name.cpp" \
        $(pkg-config --libs "$@") ${LDFLAGS:-} -o "$out/$prog.$$.tmp"
    mv -f "$out/$prog.$$.tmp" "$out/$prog"     # its own temporary name: the session start may build at the same time
}
# TRAWL, the web browser, is a project of its own since 2026-12-19 (github.com/zoria-project/trawl), like Weles: from
# the project beside this checkout (or TRAWL_SRC), else from vendor/trawl (scripts/vendor-trawl.sh). Here it is still
# bin/zoria-dragnet, `app.sh dragnet`, with the dragnet folders and app id (TRAWL_ZORIA).
(
tsrc=${TRAWL_SRC:-}
if [ -z "$tsrc" ]; then
    if [ -z "${ZORIA_PACKAGING:-}" ] && [ -f "$HOME/Projects/trawl/src/trawl.cpp" ]; then tsrc="$HOME/Projects/trawl"; else tsrc="$root/vendor/trawl"; fi
fi
src="$tsrc/src"
[ "$only" != dragnet ] || only=trawl
part_of() { case $1 in trawl) echo trawl ;; *) echo "$1" ;; esac; }
CXXFLAGS="${CXXFLAGS:-} -DTRAWL_ZORIA" target=zoria-dragnet build trawl Qt6WebEngineWidgets Qt6Network Qt6Sql Qt6DBus libgcrypt
)
build raven Qt6Core Qt6Network                 # RAVEN, files over the network (ROADMAP 27)
build cart Qt6Core Qt6DBus                     # CART's helpers: the Steam library, files, thumbnails, the pad, MPRIS (ROADMAP 199)
build portal Qt6Core Qt6DBus                   # xdg-desktop-portal-zoria: the preset's colours for every app, INDEX as the file chooser (ROADMAP 204)
# Weles works without KDE. Use the installed syntax definitions when available.
# Two programs from one source: zoria-weles, the desktop's editor (WELES_ZORIA: STYX, the ZORIA menu, windows as files
# over FUSE), and weles-plain, the editor alone, for any desktop. They compile side by side.
# Weles is a project of its own since 2026-12-19 (github.com/zoria-project/weles), like LACQUER: built from the
# project when it is beside this checkout (or where WELES_SRC says), else from the copy kept here (vendor/weles,
# scripts/vendor-weles.sh). STYX's rules come from tools/fs (plumber.hpp, on the include path); both programs keep
# their things where they always had them in ZORIA, ~/.config/zoria (WELES_HOME_ZORIA for weles-plain).
(
wsrc=${WELES_SRC:-}
if [ -z "$wsrc" ]; then
    if [ -z "${ZORIA_PACKAGING:-}" ] && [ -f "$HOME/Projects/weles/src/weles.cpp" ]; then wsrc="$HOME/Projects/weles"; else wsrc="$root/vendor/weles"; fi
fi
src="$wsrc/src"
CXXFLAGS="${CXXFLAGS:-} -I$root/tools/fs"
if pkg-config --atleast-version=0.3 vterm; then
    CXXFLAGS="${CXXFLAGS:-} -DWELES_VTERM $(pkg-config --cflags vterm)"
    LDFLAGS="${LDFLAGS:-} $(pkg-config --libs vterm) -lutil"
fi
if [ -f /usr/include/KF6/KSyntaxHighlighting/KSyntaxHighlighting/Repository ]; then
    CXXFLAGS="${CXXFLAGS:-} -DWELES_SYNTAX -I/usr/include/KF6/KSyntaxHighlighting" LDFLAGS="${LDFLAGS:-} -lKF6SyntaxHighlighting"
fi
if pkg-config --exists fuse3; then
    (CXXFLAGS="${CXXFLAGS:-} -DWELES_ZORIA $(pkg-config --cflags fuse3)" LDFLAGS="${LDFLAGS:-} $(pkg-config --libs fuse3) -pthread"
     build weles Qt6Widgets Qt6Network ncursesw) &
    zoria=$!
else
    echo "build-apps.sh: zoria-weles needs fuse3 for its windows as files (sudo pacman -S --needed fuse3)" >&2
    zoria=
fi
plain=0
(CXXFLAGS="${CXXFLAGS:-} -DWELES_HOME_ZORIA" target=weles-plain build weles Qt6Widgets Qt6Network ncursesw) || plain=1
if [ -n "$zoria" ]; then wait "$zoria" || exit 1; fi
[ "$plain" = 0 ] || exit 1
if { [ -z "$only" ] || [ "$only" = weles ]; } && [ -x "$out/zoria-weles" ]; then
    # `min`, the name it had first, leads to Weles too; a min link left by an older build is moved over
    [ "$(readlink "$out/min" 2>/dev/null)" != zoria-min ] || rm -f "$out/min"
    for alias in weles min; do
        if [ ! -e "$out/$alias" ] && [ ! -L "$out/$alias" ]; then
            ln -s zoria-weles "$out/$alias" || [ -L "$out/$alias" ]
        fi
    done
fi
)
# INDEX, the file manager (ROADMAP 40), is a project of its own since 2026-12-19 (github.com/zoria-project/index):
# from the project beside this checkout (or INDEX_SRC), else from vendor/index (scripts/vendor-index.sh). Here it is
# still bin/zoria-files, `app.sh files`, keeping ~/.config/zoria/index.json (INDEX_ZORIA).
(
isrc=${INDEX_SRC:-}
if [ -z "$isrc" ]; then
    if [ -z "${ZORIA_PACKAGING:-}" ] && [ -f "$HOME/Projects/index/src/index.cpp" ]; then isrc="$HOME/Projects/index"; else isrc="$root/vendor/index"; fi
fi
src="$isrc/src"
[ "$only" != files ] || only=index
part_of() { case $1 in index) echo index ;; *) echo "$1" ;; esac; }
CXXFLAGS="${CXXFLAGS:-} -DINDEX_ZORIA" target=zoria-files build index Qt6Widgets
)

# LACQUER, the music player (SHELLAC until 2026-12-19), is a project of its own (~/Projects/lacquer,
# github.com/zoria-project/lacquer). ZORIA ships it: built from the project when
# it is beside this checkout (or where LACQUER_SRC says), else from the copy this repository carries (vendor/lacquer,
# kept equal to the project's last commit by scripts/vendor-lacquer.sh). Here its program is bin/zoria-music, so that
# scripts/app.sh music starts it like the others.
build_lacquer() {
    [ -z "$only" ] || [ "$only" = music ] || return 0
    [ -z "$chosen" ] || ! left_out music || return 0
    s=${LACQUER_SRC:-}
    if [ -z "$s" ]; then
        if [ -z "${ZORIA_PACKAGING:-}" ] && [ -f "$HOME/Projects/lacquer/build.sh" ]; then s="$HOME/Projects/lacquer"; else s="$root/vendor/lacquer"; fi
    fi
    [ -f "$s/build.sh" ] || return 0
    if [ "$stale" = 1 ] && [ -x "$out/zoria-music" ]; then
        newer=$(find "$s/src" "$s/build.sh" -newer "$out/zoria-music" 2>/dev/null | head -n 1)
        [ -z "$newer" ] && return 0
    fi
    tmp=$(mktemp -d)
    if sh "$s/build.sh" "$tmp"; then mv -f "$tmp/lacquer" "$out/zoria-music"; rc=0; else rc=1; fi
    rmdir "$tmp" 2>/dev/null || true
    return $rc
}
build_lacquer

# LOCKET, the password manager, is a project of its own (~/Projects/locket) since 2026-12-22, shipped like LACQUER: from
# the project beside this checkout (or LOCKET_SRC), else from vendor/locket (scripts/vendor-locket.sh). Here it is
# bin/zoria-locket, `app.sh locket`; the shell's LOCKET panel opens it.
build_locket() {
    [ -z "$only" ] || [ "$only" = locket ] || return 0
    [ -z "$chosen" ] || ! left_out locket || return 0
    s=${LOCKET_SRC:-}
    if [ -z "$s" ]; then
        if [ -z "${ZORIA_PACKAGING:-}" ] && [ -f "$HOME/Projects/locket/build.sh" ]; then s="$HOME/Projects/locket"; else s="$root/vendor/locket"; fi
    fi
    [ -f "$s/build.sh" ] || return 0
    if [ "$stale" = 1 ] && [ -x "$out/zoria-locket" ]; then
        newer=$(find "$s/src" "$s/build.sh" -newer "$out/zoria-locket" 2>/dev/null | head -n 1)
        [ -z "$newer" ] && return 0
    fi
    pkg-config --exists Qt6Widgets Qt6Xml Qt6DBus Qt6Svg libgcrypt zlib || { echo "build-apps.sh: locket needs Qt 6 with Svg, libgcrypt and zlib (pkg-config)" >&2; return 1; }
    tmp=$(mktemp -d)
    if sh "$s/build.sh" "$tmp" >/dev/null; then mv -f "$tmp/locket" "$out/zoria-locket"; rc=0; else rc=1; fi
    rmdir "$tmp" 2>/dev/null || true
    return $rc
}
build_locket

# NOX, the local agent, is a project of its own (~/Projects/nox) since 2026-12-22, shipped like LACQUER: from
# the project beside this checkout (or NOX_SRC), else from vendor/nox (scripts/vendor-nox.sh). Here it is
# bin/zoria-nox, `app.sh nox`; its window, its engine and its models are one program (NOX_ZORIA: with the desktop).
build_nox() {
    [ -z "$only" ] || [ "$only" = nox ] || return 0
    [ -z "$chosen" ] || ! left_out nox || return 0
    s=${NOX_SRC:-}
    if [ -z "$s" ]; then
        if [ -z "${ZORIA_PACKAGING:-}" ] && [ -f "$HOME/Projects/nox/build.sh" ]; then s="$HOME/Projects/nox"; else s="$root/vendor/nox"; fi
    fi
    [ -f "$s/build.sh" ] || return 0
    if [ "$stale" = 1 ] && [ -x "$out/zoria-nox" ]; then
        newer=$(find "$s/src" "$s/assets" "$s/build.sh" -newer "$out/zoria-nox" 2>/dev/null | head -n 1)
        [ -z "$newer" ] && return 0
    fi
    pkg-config --exists Qt6Widgets Qt6Network Qt6DBus || { echo "build-apps.sh: nox needs Qt 6 (pkg-config)" >&2; return 1; }
    tmp=$(mktemp -d)
    if CXXFLAGS="${CXXFLAGS:-} -DNOX_ZORIA" sh "$s/build.sh" "$tmp" >/dev/null; then mv -f "$tmp/nox" "$out/zoria-nox"; rc=0; else rc=1; fi
    rmdir "$tmp" 2>/dev/null || true
    return $rc
}
build_nox

# SIPHON, the downloader, is a project of its own (~/Projects/siphon) since 2026-12-22, shipped like LACQUER: from
# the project beside this checkout (or SIPHON_SRC), else from vendor/siphon (scripts/vendor-siphon.sh). Here it is
# bin/zoria-siphon, `app.sh siphon`; its window and its queue are one program (SIPHON_ZORIA: with the desktop).
build_siphon() {
    [ -z "$only" ] || [ "$only" = siphon ] || return 0
    [ -z "$chosen" ] || ! left_out siphon || return 0
    s=${SIPHON_SRC:-}
    if [ -z "$s" ]; then
        if [ -z "${ZORIA_PACKAGING:-}" ] && [ -f "$HOME/Projects/siphon/build.sh" ]; then s="$HOME/Projects/siphon"; else s="$root/vendor/siphon"; fi
    fi
    [ -f "$s/build.sh" ] || return 0
    if [ "$stale" = 1 ] && [ -x "$out/zoria-siphon" ]; then
        newer=$(find "$s/src" "$s/build.sh" -newer "$out/zoria-siphon" 2>/dev/null | head -n 1)
        [ -z "$newer" ] && return 0
    fi
    pkg-config --exists Qt6Widgets Qt6DBus || { echo "build-apps.sh: siphon needs Qt 6 (pkg-config)" >&2; return 1; }
    tmp=$(mktemp -d)
    if CXXFLAGS="${CXXFLAGS:-} -DSIPHON_ZORIA" sh "$s/build.sh" "$tmp" >/dev/null; then mv -f "$tmp/siphon" "$out/zoria-siphon"; rc=0; else rc=1; fi
    rmdir "$tmp" 2>/dev/null || true
    return $rc
}
build_siphon

# STRATA, the day journal, is a project of its own (~/Projects/strata) since 2026-12-22, shipped like LACQUER: from
# the project beside this checkout (or STRATA_SRC), else from vendor/strata (scripts/vendor-strata.sh). Here it is
# bin/zoria-strata, `app.sh strata`; the shell keeps the record, this shows it (STRATA_ZORIA: with the desktop).
build_strata() {
    [ -z "$only" ] || [ "$only" = strata ] || return 0
    [ -z "$chosen" ] || ! left_out strata || return 0
    s=${STRATA_SRC:-}
    if [ -z "$s" ]; then
        if [ -z "${ZORIA_PACKAGING:-}" ] && [ -f "$HOME/Projects/strata/build.sh" ]; then s="$HOME/Projects/strata"; else s="$root/vendor/strata"; fi
    fi
    [ -f "$s/build.sh" ] || return 0
    if [ "$stale" = 1 ] && [ -x "$out/zoria-strata" ]; then
        newer=$(find "$s/src" "$s/build.sh" -newer "$out/zoria-strata" 2>/dev/null | head -n 1)
        [ -z "$newer" ] && return 0
    fi
    pkg-config --exists Qt6Widgets Qt6DBus || { echo "build-apps.sh: strata needs Qt 6 (pkg-config)" >&2; return 1; }
    tmp=$(mktemp -d)
    if CXXFLAGS="${CXXFLAGS:-} -DSTRATA_ZORIA" sh "$s/build.sh" "$tmp" >/dev/null; then mv -f "$tmp/strata" "$out/zoria-strata"; rc=0; else rc=1; fi
    rmdir "$tmp" 2>/dev/null || true
    return $rc
}
build_strata

# SCRIM, the wallpapers, is a project of its own (~/Projects/scrim) since 2026-12-23, shipped like LACQUER: from the
# project beside this checkout (or SCRIM_SRC), else from vendor/scrim (scripts/vendor-scrim.sh). Here it is
# bin/zoria-scrim, `app.sh scrim`; the shell starts it to draw the living ones (services/Scenes.qml). Its scenes are
# read from vendor/scrim/scenes.
build_scrim() {
    [ -z "$only" ] || [ "$only" = scrim ] || return 0
    [ -z "$chosen" ] || ! left_out scrim || return 0
    s=${SCRIM_SRC:-}
    if [ -z "$s" ]; then
        if [ -z "${ZORIA_PACKAGING:-}" ] && [ -f "$HOME/Projects/scrim/build.sh" ]; then s="$HOME/Projects/scrim"; else s="$root/vendor/scrim"; fi
    fi
    [ -f "$s/build.sh" ] || return 0
    if [ "$stale" = 1 ] && [ -x "$out/zoria-scrim" ]; then
        newer=$(find "$s/src" "$s/build.sh" -newer "$out/zoria-scrim" 2>/dev/null | head -n 1)
        [ -z "$newer" ] && return 0
    fi
    pkg-config --exists Qt6Widgets Qt6OpenGL Qt6Network Qt6DBus Qt6Svg egl glesv2 && [ -e /usr/include/LayerShellQt/Window ] || { echo "build-apps.sh: scrim needs Qt 6 with Qt SVG, EGL and layer-shell-qt" >&2; return 1; }
    tmp=$(mktemp -d)
    if CXXFLAGS="${CXXFLAGS:-} -DSCRIM_ZORIA" sh "$s/build.sh" "$tmp" >/dev/null; then mv -f "$tmp/scrim" "$out/zoria-scrim"; rc=0; else rc=1; fi
    rmdir "$tmp" 2>/dev/null || true
    return $rc
}
build_scrim

# SYSADMIN, the admin panel, is a project of its own (~/Projects/sysadmin) since 2026-12-23, shipped like LACQUER: from
# the project beside this checkout (or SYSADMIN_SRC), else from vendor/sysadmin (scripts/vendor-sysadmin.sh). Here it is
# bin/zoria-sysadmin, `app.sh sysadmin`; SYSADMIN_ZORIA: with the desktop (whether NOX may be asked from here).
build_sysadmin() {
    [ -z "$only" ] || [ "$only" = sysadmin ] || return 0
    [ -z "$chosen" ] || ! left_out sysadmin || return 0
    s=${SYSADMIN_SRC:-}
    if [ -z "$s" ]; then
        if [ -z "${ZORIA_PACKAGING:-}" ] && [ -f "$HOME/Projects/sysadmin/build.sh" ]; then s="$HOME/Projects/sysadmin"; else s="$root/vendor/sysadmin"; fi
    fi
    [ -f "$s/build.sh" ] || return 0
    if [ "$stale" = 1 ] && [ -x "$out/zoria-sysadmin" ]; then
        newer=$(find "$s/src" "$s/packaging/sysadmin.svg" "$s/build.sh" -newer "$out/zoria-sysadmin" 2>/dev/null | head -n 1)
        [ -z "$newer" ] && return 0
    fi
    pkg-config --exists Qt6Widgets Qt6DBus Qt6Svg vterm || { echo "build-apps.sh: sysadmin needs Qt 6 with Qt SVG, and libvterm (pkg-config)" >&2; return 1; }
    tmp=$(mktemp -d)
    if CXXFLAGS="${CXXFLAGS:-} -DSYSADMIN_ZORIA" sh "$s/build.sh" "$tmp" >/dev/null; then mv -f "$tmp/sysadmin" "$out/zoria-sysadmin"; rc=0; else rc=1; fi
    rmdir "$tmp" 2>/dev/null || true
    return $rc
}
build_sysadmin

# WPenguins, penguins on the windows, is a project of its own (~/Projects/wpenguins) since 2026-12-24, shipped like LACQUER:
# from the project beside this checkout (or WPENGUINS_SRC), else from vendor/wpenguins (scripts/vendor-wpenguins.sh). Here it
# is bin/zoria-wpenguins; the shell starts it while they are out (services/Penguins.qml).
build_wpenguins() {
    [ -z "$only" ] || [ "$only" = wpenguins ] || return 0
    [ -z "$chosen" ] || ! left_out wpenguins || return 0
    s=${WPENGUINS_SRC:-}
    if [ -z "$s" ]; then
        if [ -z "${ZORIA_PACKAGING:-}" ] && [ -f "$HOME/Projects/wpenguins/build.sh" ]; then s="$HOME/Projects/wpenguins"; else s="$root/vendor/wpenguins"; fi
    fi
    [ -f "$s/build.sh" ] || return 0
    if [ "$stale" = 1 ] && [ -x "$out/zoria-wpenguins" ]; then
        newer=$(find "$s/src" "$s/build.sh" -newer "$out/zoria-wpenguins" 2>/dev/null | head -n 1)
        [ -z "$newer" ] && return 0
    fi
    pkg-config --exists Qt6Gui Qt6Network Qt6DBus && [ -e /usr/include/LayerShellQt/Window ] || { echo "build-apps.sh: wpenguins needs Qt 6 and layer-shell-qt" >&2; return 1; }
    tmp=$(mktemp -d)
    if sh "$s/build.sh" "$tmp" >/dev/null; then mv -f "$tmp/wpenguins" "$out/zoria-wpenguins"; rc=0; else rc=1; fi
    rmdir "$tmp" 2>/dev/null || true
    return $rc
}
build_wpenguins
