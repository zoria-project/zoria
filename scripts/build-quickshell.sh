#!/bin/sh
# build-quickshell.sh — Quickshell at the pinned commit (packaging/quickshell.pin), built against this system's Qt, for
# ZORIA alone: into ~/.local/share/zoria/quickshell, as you, no root. The session puts its bin/ first on PATH while it
# matches the system's Qt (scripts/session-common.sh); a Qt update makes it stale, and the next build rebuilds it from
# the source already here. Nothing is downloaded unless asked (--fetch): the installer asks you first.
#
#   build-quickshell.sh --check        what is here: pinned, built, against which Qt; exit 0 when fresh
#   build-quickshell.sh --fetch        fetch the pinned commit (git, from the pin's repo), then build
#   build-quickshell.sh [--if-stale]   build from the source already fetched (only when stale, with --if-stale)
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
pin=${ZORIA_QS_PIN:-$root/packaging/quickshell.pin}
src=${ZORIA_QS_SRC:-${XDG_CACHE_HOME:-$HOME/.cache}/zoria/quickshell-src}
prefix=${ZORIA_QS_PREFIX:-${XDG_DATA_HOME:-$HOME/.local/share}/zoria/quickshell}
stamp="$prefix/zoria-pin"

value() { sed -n "s/^$1=//p" "$pin" | head -n 1; }
repo=$(value repo); commit=$(value commit); version=$(value version); needs=$(value makedepends)
[ -n "$repo" ] && [ -n "$commit" ] || { echo "build-quickshell.sh: no repo or commit in $pin" >&2; exit 2; }
case $commit in *[!0-9a-f]*|"") echo "build-quickshell.sh: the pin is not a full commit: $commit" >&2; exit 2 ;; esac
[ "${#commit}" = 40 ] || { echo "build-quickshell.sh: the pin is not a full commit: $commit" >&2; exit 2; }

# the system's Qt, as the library names it (libQt6Core.so.6.12.1 -> 6.12.1); tests say it
qt_version() {
    if [ -n "${ZORIA_QT_VERSION:-}" ]; then echo "$ZORIA_QT_VERSION"; return; fi
    for d in /usr/lib /usr/lib64 /usr/lib/x86_64-linux-gnu; do
        f=$(readlink -f "$d/libQt6Core.so.6" 2>/dev/null) || continue
        [ -e "$f" ] && { echo "${f##*libQt6Core.so.}"; return; }
    done
    echo unknown
}
qt=$(qt_version)
built_commit=$(sed -n 's/^commit=//p' "$stamp" 2>/dev/null || true)
built_qt=$(sed -n 's/^qt=//p' "$stamp" 2>/dev/null || true)
fresh() { [ -x "$prefix/bin/qs" ] && [ "$built_commit" = "$commit" ] && [ "$built_qt" = "$qt" ]; }
have_source() { [ "$(git -C "$src" rev-parse HEAD 2>/dev/null || true)" = "$commit" ]; }

mode=build
case "${1:-}" in
    --check) mode=check ;;
    --fetch) mode=fetch ;;
    --if-stale) mode=stale ;;
    "") ;;
    *) echo "usage: build-quickshell.sh [--check | --fetch | --if-stale]" >&2; exit 2 ;;
esac

if [ "$mode" = check ]; then
    echo "pinned   Quickshell $version at ${commit%"${commit#????????????}"} ($repo)"
    echo "system   Qt $qt"
    if [ -x "$prefix/bin/qs" ]; then echo "built    ${built_commit:-?} against Qt ${built_qt:-?}, in $prefix"; else echo "built    not yet"; fi
    if have_source; then echo "source   here ($src)"; else echo "source   not fetched (build-quickshell.sh --fetch downloads it)"; fi
    if fresh; then echo "state    fresh"; exit 0; fi
    if [ -x "$prefix/bin/qs" ] && [ "$built_commit" = "$commit" ]; then echo "state    stale: Qt changed, rebuild"; else echo "state    not built at the pin"; fi
    exit 1
fi
[ "$mode" != stale ] || ! fresh || exit 0

if [ "$mode" = fetch ]; then
    command -v git >/dev/null || { echo "build-quickshell.sh: fetching needs git" >&2; exit 1; }
    if ! have_source; then
        mkdir -p "$src"
        [ -d "$src/.git" ] || git -C "$src" init -q
        git -C "$src" remote remove pin 2>/dev/null || true
        git -C "$src" remote add pin "$repo"
        echo "fetching Quickshell ${commit%"${commit#????????????}"} from $repo" >&2
        git -C "$src" fetch -q --depth 1 pin "$commit"
        git -C "$src" -c advice.detachedHead=false checkout -q --force FETCH_HEAD
    fi
fi
have_source || { echo "build-quickshell.sh: the source of the pinned commit is not here; build-quickshell.sh --fetch downloads it" >&2; exit 1; }
[ -z "$(git -C "$src" status --porcelain 2>/dev/null)" ] || { echo "build-quickshell.sh: $src has changes of its own; not built" >&2; exit 1; }

missing=""
for c in cmake ninja c++ pkg-config; do command -v "$c" >/dev/null || missing="$missing $c"; done
[ -z "$missing" ] || { echo "build-quickshell.sh: building needs$missing (Arch: sudo pacman -S --needed $needs)" >&2; exit 1; }

build="$src.build"                              # beside the source, which stays as fetched
cmake -S "$src" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX="$prefix" \
    -DDISTRIBUTOR="ZORIA (pinned, $version)" ${ZORIA_QS_CMAKE_FLAGS:-} >&2
cmake --build "$build" >&2
part="$prefix.zoria-part"
rm -rf "$part"
DESTDIR="$part" cmake --install "$build" >&2
# the new build replaces the old one whole, never half of one under the running shell
mkdir -p "$(dirname "$prefix")"
if [ -d "$prefix" ]; then mv "$prefix" "$prefix.zoria-old"; fi
mv "$part$prefix" "$prefix"
rm -rf "$part" "$prefix.zoria-old"
printf 'commit=%s\nqt=%s\nversion=%s\n' "$commit" "$qt" "$version" > "$stamp"
echo "Quickshell $version (${commit%"${commit#????????????}"}) built against Qt $qt: $prefix/bin/qs"
