#!/bin/sh
# build-wayfire-deco.sh [--if-stale] [OUT_DIR] — ReviSH's Wayfire window frames (integrations/wayfire/revish-deco), built
# as your user for the installed Wayfire into ~/.local/share/revish/wayfire-plugins (the package builds its own into
# /usr/lib/revish). A plugin built for another Wayfire would not load: --if-stale rebuilds only then, and the session
# start runs it that way. Needs wayfire's headers (the wayfire package has them), a C++ compiler and pkg-config.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
stale=0
[ "${1:-}" = "--if-stale" ] && { stale=1; shift; }
out="${1:-${XDG_DATA_HOME:-$HOME/.local/share}/revish/wayfire-plugins}"
src="$root/integrations/wayfire/revish-deco/revish-deco.cpp"
version=$(pkg-config --modversion wayfire 2>/dev/null) || { echo "wayfire's headers are not installed (sudo pacman -S --needed wayfire)" >&2; exit 1; }
stamp="$out/revish-deco.version"
if [ "$stale" = 1 ] && [ -f "$out/revish-deco.so" ] && [ "$(cat "$stamp" 2>/dev/null)" = "$version" ] && [ ! "${src%/*}/dialog.hpp" -nt "$out/revish-deco.so" ] && [ ! "$src" -nt "$out/revish-deco.so" ]; then
    exit 0
fi
# the package's own, built for this Wayfire, is just as good
if [ "$stale" = 1 ] && [ ! -f "$out/revish-deco.so" ] && [ "$(cat /usr/lib/revish/revish-deco.version 2>/dev/null)" = "$version" ]; then
    exit 0
fi
mkdir -p "$out"
tmp="$out/.revish-deco.so.$$"
${CXX:-c++} -std=c++20 -O2 -fPIC -shared -DWLR_USE_UNSTABLE -DWAYFIRE_PLUGIN ${CXXFLAGS:-} \
    $(pkg-config --cflags wayfire wlroots-0.20 cairo pango pangocairo) "$src" \
    $(pkg-config --libs wayfire cairo pango pangocairo) ${LDFLAGS:-} -o "$tmp"
mv "$tmp" "$out/revish-deco.so"
printf '%s\n' "$version" > "$stamp"
echo "$out/revish-deco.so"
