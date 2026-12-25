#!/bin/sh
# Login entry for the ZORIA hyprland and wayfire sessions. Usage: start-session.sh hyprland|wayfire
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
comp=${1:-}
cfg="${XDG_CONFIG_HOME:-$HOME/.config}"
# what the shell left under its earlier names (revish, zaiac) takes the name ZORIA before anything here reads or writes
# a zoria folder: the preset chosen under ZAIAC is read from where it now is, and no new zoria folder grows beside the
# old one (session.sh runs it too; the second time it finds nothing to do). Never in a test.
[ -n "${ZORIA_TEST:-}" ] || sh "$root/scripts/rename-to-zoria.sh" >&2 || true
preset=$(cat "$cfg/zoria/preset" 2>/dev/null || echo standard)
export ZORIA_REAL_SESSION=1
export XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=$comp XDG_SESSION_DESKTOP=$comp ZORIA_COMPOSITOR=$comp
export QT_QPA_PLATFORMTHEME="$(sh "$root/scripts/qt-theme.sh")" QT_QPA_PLATFORM="wayland;xcb" MOZ_ENABLE_WAYLAND=1
# Original cursor theme ships in the repo; make it visible to the toolkits (never overwrite the user's copy).
icons="${XDG_DATA_HOME:-$HOME/.local/share}/icons"
for name in zoria-aero zoria-win31 zoria-amiga zoria-ibm-3270 zoria-ms-dos zoria-nextstep zoria-bsd \
            zoria-progman zoria-drawers zoria-mainframe-green zoria-vga-blue; do    # renamed in 2026-12; the PROGMAN family taken out
    grep -qs "ZORIA" "$icons/$name/index.theme" && rm -rf "${icons:?}/$name"
done
for theme in "$root"/assets/cursors/*/; do
    name=$(basename "$theme")
    [ -d "$icons/$name" ] || { mkdir -p "$icons" && cp -r "$theme" "$icons/$name"; } 2>/dev/null || true
done
# ZORIA's Wayfire frames (zoria-deco): rebuilt for this Wayfire when it was built for another (a second or two, only after a
# Wayfire update); without it the stock frames are used, the adapter checks.
if [ "$comp" = wayfire ] && command -v pkg-config >/dev/null 2>&1; then
    log="${XDG_CACHE_HOME:-$HOME/.cache}/zoria"
    mkdir -p "$log" 2>/dev/null && nice -n 10 sh "$root/scripts/build-wayfire-deco.sh" --if-stale >"$log/wayfire-deco-build.log" 2>&1 || true
fi
# Never delay the first frame for a source timestamp. Install/update builds the
# helper before login. Only a new checkout without a binary needs bootstrapping.
if [ ! -x "$root/bin/zoria-helper" ] && [ -w "$root" ]; then
    nice -n 10 sh "$root/scripts/build-helper.sh" --if-stale >&2 || true
fi
"$root/bin/zoria-helper" apply "$comp" "$preset" >&2 || echo "zoria: adapter failed; starting with the existing config" >&2
# Quickshell at ZORIA's pin (scripts/build-quickshell.sh, ROADMAP 10), when it is built for this system's Qt: first on
# PATH for everything the session starts, so the shell and every `qs ipc` run the same build. After a Qt update it is
# stale: the system's quickshell this time (if there is one), and a rebuild in the background for the next login.
pinned="${XDG_DATA_HOME:-$HOME/.local/share}/zoria/quickshell/bin"
if [ -z "${ZORIA_TEST:-}" ] && [ -x "$pinned/qs" ]; then
    if sh "$root/scripts/build-quickshell.sh" --check >/dev/null 2>&1 || ! command -v qs >/dev/null 2>&1; then
        PATH="$pinned:$PATH"; export PATH
    fi
    sh "$root/scripts/build-quickshell.sh" --check >/dev/null 2>&1 || { mkdir -p "${XDG_CACHE_HOME:-$HOME/.cache}/zoria" 2>/dev/null
        ( nice -n 19 sh "$root/scripts/build-quickshell.sh" --if-stale >"${XDG_CACHE_HOME:-$HOME/.cache}/zoria/quickshell-rebuild.log" 2>&1 & ); } || true
fi
# a session bus where the login brings none (no systemd --user): the compositor and all it starts live inside it
bus=""
if [ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ] && [ ! -S "${XDG_RUNTIME_DIR:-/-}/bus" ] && command -v dbus-run-session >/dev/null 2>&1; then bus="dbus-run-session --"; fi
# shellcheck disable=SC2086
case "$comp" in
    # Each compositor starts from ZORIA's own generated file: your own hyprland.lua / wayfire.ini are neither read nor changed.
    hyprland)
        # hyprbars and borders-plus-plus are built for one Hyprland build and refused after an update. If they were built here
        # and are now stale, rebuild in the background: this start goes without them, the next one has them.
        cache="${XDG_CACHE_HOME:-$HOME/.cache}/zoria"
        mkdir -p "$cache" 2>/dev/null && ( nice -n 10 sh "$root/scripts/build-hyprland-plugins.sh" --if-stale >"$cache/hyprland-plugins-rebuild.log" 2>&1 & ) || true
        # 0.57 reads only Lua; the hyprlang file is kept for 0.56 and older
        conf="$cfg/hypr/zoria-session.conf"
        if [ -f "$cfg/hypr/zoria-session.lua" ] && ! Hyprland --version 2>/dev/null | grep -q "Hyprland 0\.5[0-6]\."; then
            conf="$cfg/hypr/zoria-session.lua"
        fi
        # through Hyprland's watchdog when there is one (0.57 warns when started without it), as the stock entry does
        if command -v start-hyprland >/dev/null 2>&1; then exec $bus start-hyprland -- -c "$conf"; fi
        exec $bus Hyprland -c "$conf" ;;
    wayfire)
        # Portals are set up by session.sh, for the stock session as well.
        exec $bus wayfire -c "$cfg/zoria/wayfire.ini" ;;
    *) echo "usage: start-session.sh hyprland|wayfire" >&2; exit 1 ;;
esac
