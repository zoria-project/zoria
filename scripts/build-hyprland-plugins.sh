#!/bin/sh
# build-hyprland-plugins.sh — title bars (hyprbars) and double borders (borders-plus-plus) for Hyprland, without hyprpm.
#
#   build-hyprland-plugins.sh            build both for the installed Hyprland and put them where ReviSH loads them from
#   build-hyprland-plugins.sh --remove   delete the built plugins (the generated config then stops loading them)
#   build-hyprland-plugins.sh --check    exit 1 when they were built for another Hyprland than the installed one
#   build-hyprland-plugins.sh --if-stale rebuild only in that case (the session start runs this in the background)
#                                        Both do nothing when the plugins were never built here: that is opting in.
#
# hyprpm is a separate package that needs root to install. This does what hyprpm would do, as your user: it clones
# https://github.com/hyprwm/hyprland-plugins, checks out the commit that repository pins for your exact Hyprland build
# (hyprpm.toml), compiles against the headers the hyprland package ships, and copies the two .so files to
# ~/.local/share/revish/hyprland-plugins. The generated Hyprland part loads them from there on the next start.
# A plugin is built for one Hyprland build: run this again after Hyprland is updated (an old plugin is refused, not loaded).
set -u
dest="${REVISH_HYPR_PLUGINS:-${XDG_DATA_HOME:-$HOME/.local/share}/revish/hyprland-plugins}"
work="${XDG_CACHE_HOME:-$HOME/.cache}/revish/hyprland-plugins"
if [ "${1:-}" = "--remove" ]; then
    rm -f "$dest/hyprbars.so" "$dest/borders-plus-plus.so" "$dest/built-for"
    echo "removed; re-apply a preset (or log in again) and Hyprland starts without them"
    exit 0
fi
hypr_commit() { Hyprland --version 2>/dev/null | sed -n 's/.*at commit \([0-9a-f]\{40\}\).*/\1/p' | head -n 1; }
if [ "${1:-}" = "--check" ] || [ "${1:-}" = "--if-stale" ]; then
    [ -f "$dest/built-for" ] || { echo "never built here: nothing to keep up to date"; exit 0; }
    now=$(hypr_commit)
    [ -n "$now" ] || { echo "could not read the Hyprland commit: leaving the plugins alone"; exit 0; }
    if [ "$(cat "$dest/built-for")" = "$now" ] && [ -f "$dest/hyprbars.so" ] && [ -f "$dest/borders-plus-plus.so" ]; then
        echo "up to date (Hyprland $now)"; exit 0
    fi
    echo "stale: built for $(cat "$dest/built-for"), Hyprland is $now"
    [ "$1" = "--check" ] && exit 1
fi
for tool in Hyprland git g++ make pkg-config; do
    command -v "$tool" >/dev/null 2>&1 || { echo "missing: $tool"; exit 1; }
done
pkg-config --exists hyprland || { echo "the Hyprland headers are missing (hyprland.pc): install the hyprland package's development files"; exit 1; }
commit=$(hypr_commit)
[ -n "$commit" ] || { echo "could not read the Hyprland commit from 'Hyprland --version'"; exit 1; }
mkdir -p "$work" "$dest"
if [ -d "$work/src/.git" ]; then
    git -C "$work/src" fetch --quiet origin || echo "note: could not fetch; using the copy already here"
else
    git clone --quiet https://github.com/hyprwm/hyprland-plugins "$work/src" || { echo "could not clone hyprland-plugins"; exit 1; }
fi
git -C "$work/src" checkout --quiet origin/HEAD 2>/dev/null || git -C "$work/src" checkout --quiet main 2>/dev/null || true
pin=$(sed -n "s/.*\[\"$commit\", *\"\([0-9a-f]\{40\}\)\"\].*/\1/p" "$work/src/hyprpm.toml" | head -n 1)
if [ -n "$pin" ]; then
    echo "Hyprland $commit -> hyprland-plugins $pin (pinned)"
    git -C "$work/src" checkout --quiet "$pin" || { echo "could not check out the pinned commit"; exit 1; }
else
    echo "no pin for Hyprland $commit: building the newest hyprland-plugins (meant for the newest Hyprland)"
fi
ok=0
for plugin in hyprbars borders-plus-plus; do
    printf '%s: ' "$plugin"
    rm -f "$work/src/$plugin/$plugin.so"
    if make -C "$work/src/$plugin" all >"$work/$plugin.log" 2>&1 && [ -f "$work/src/$plugin/$plugin.so" ]; then
        cp "$work/src/$plugin/$plugin.so" "$dest/$plugin.so.new" && mv "$dest/$plugin.so.new" "$dest/$plugin.so"
        echo "built -> $dest/$plugin.so"
        ok=1
    else
        echo "FAILED (see $work/$plugin.log)"
    fi
done
[ "$ok" = 1 ] || exit 1
printf '%s\n' "$commit" > "$dest/built-for"
echo "Re-apply a preset or log in again: the generated Hyprland part now loads them."
