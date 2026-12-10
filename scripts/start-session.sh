#!/bin/sh
# Login entry for the ReviSH hyprland and wayfire sessions. Usage: start-session.sh hyprland|wayfire
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
comp=${1:-}
cfg="${XDG_CONFIG_HOME:-$HOME/.config}"
preset=$(cat "$cfg/revish/preset" 2>/dev/null || echo standard)
export REVISH_REAL_SESSION=1
export XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=$comp XDG_SESSION_DESKTOP=$comp REVISH_COMPOSITOR=$comp
export QT_QPA_PLATFORMTHEME="$(sh "$root/scripts/qt-theme.sh")" QT_QPA_PLATFORM="wayland;xcb" MOZ_ENABLE_WAYLAND=1
# Original cursor theme ships in the repo; make it visible to the toolkits (never overwrite the user's copy).
icons="${XDG_DATA_HOME:-$HOME/.local/share}/icons"
for name in revish-aero revish-win31 revish-amiga revish-ibm-3270 revish-ms-dos revish-nextstep revish-bsd \
            revish-progman revish-drawers revish-mainframe-green revish-vga-blue; do    # renamed in 2026-12; the PROGMAN family taken out
    grep -qs "ReviSH" "$icons/$name/index.theme" && rm -rf "${icons:?}/$name"
done
for theme in "$root"/assets/cursors/*/; do
    name=$(basename "$theme")
    [ -d "$icons/$name" ] || { mkdir -p "$icons" && cp -r "$theme" "$icons/$name"; } 2>/dev/null || true
done
# ReviSH's Wayfire frames (revish-deco): rebuilt for this Wayfire when it was built for another (a second or two, only after a
# Wayfire update); without it the stock frames are used, the adapter checks.
if [ "$comp" = wayfire ] && command -v pkg-config >/dev/null 2>&1; then
    log="${XDG_CACHE_HOME:-$HOME/.cache}/revish"
    mkdir -p "$log" 2>/dev/null && nice -n 10 sh "$root/scripts/build-wayfire-deco.sh" --if-stale >"$log/wayfire-deco-build.log" 2>&1 || true
fi
# the helper (the adapters, scanner, SONAR, Wayfire's IPC, the idle supervisor: tools/helper, C++): built here when it is
# missing or its source is newer, before it writes the compositor's configuration below (only the changed files compile);
# a packaged ReviSH ships it built
if [ -w "$root" ]; then
    nice -n 10 sh "$root/scripts/build-helper.sh" --if-stale >&2 || true
fi
"$root/bin/revish-helper" apply "$comp" "$preset" >&2 || echo "revish: adapter failed; starting with the existing config" >&2
case "$comp" in
    # Each compositor starts from ReviSH's own generated file: your own hyprland.lua / wayfire.ini are neither read nor changed.
    hyprland)
        # hyprbars and borders-plus-plus are built for one Hyprland build and refused after an update. If they were built here
        # and are now stale, rebuild in the background: this start goes without them, the next one has them.
        cache="${XDG_CACHE_HOME:-$HOME/.cache}/revish"
        mkdir -p "$cache" 2>/dev/null && ( nice -n 10 sh "$root/scripts/build-hyprland-plugins.sh" --if-stale >"$cache/hyprland-plugins-rebuild.log" 2>&1 & ) || true
        # 0.57 reads only Lua; the hyprlang file is kept for 0.56 and older
        conf="$cfg/hypr/revish-session.conf"
        if [ -f "$cfg/hypr/revish-session.lua" ] && ! Hyprland --version 2>/dev/null | grep -q "Hyprland 0\.5[0-6]\."; then
            conf="$cfg/hypr/revish-session.lua"
        fi
        # through Hyprland's watchdog when there is one (0.57 warns when started without it), as the stock entry does
        if command -v start-hyprland >/dev/null 2>&1; then exec start-hyprland -- -c "$conf"; fi
        exec Hyprland -c "$conf" ;;
    wayfire)
        # Portals are set up by session.sh, for the stock session as well.
        exec wayfire -c "$cfg/revish/wayfire.ini" ;;
    *) echo "usage: start-session.sh hyprland|wayfire" >&2; exit 1 ;;
esac
