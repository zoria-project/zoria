#!/bin/sh
# In-session supervisor for hyprland and wayfire (the labwc one is scripts/labwc-session.sh).
# Starts only what this session owns; never kills another desktop. Usage: session.sh hyprland|wayfire
set -u
# Only a login session may start this: the ZORIA login entry (start-session.sh) or the autostart line ZORIA writes into
# the stock Hyprland / Wayfire configuration; both set ZORIA_REAL_SESSION=1. This script edits the user-wide systemd and
# D-Bus activation environment, so it must never run inside a test (tests/privatewl.py sets ZORIA_TEST) or twice.
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
[ -n "${ZORIA_BASE_STATE_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_STATE_HOME:-}" "${ZAIAC_BASE_STATE_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_STATE_HOME=$_w; break ;; esac; done
[ -n "${ZORIA_COMPOSITOR:-}${ZORIA_TEST:-}" ] || { ZORIA_COMPOSITOR=${REVISH_COMPOSITOR:-${ZAIAC_COMPOSITOR:-}}; [ -n "$ZORIA_COMPOSITOR" ] || unset ZORIA_COMPOSITOR; }
[ -n "${ZORIA_REAL_SESSION:-}${ZORIA_TEST:-}" ] || { ZORIA_REAL_SESSION=${REVISH_REAL_SESSION:-${ZAIAC_REAL_SESSION:-}}; [ -n "$ZORIA_REAL_SESSION" ] || unset ZORIA_REAL_SESSION; }
[ -n "${ZORIA_SUPERVISED:-}${ZORIA_TEST:-}" ] || { ZORIA_SUPERVISED=${REVISH_SUPERVISED:-${ZAIAC_SUPERVISED:-}}; [ -n "$ZORIA_SUPERVISED" ] || unset ZORIA_SUPERVISED; }
[ "${ZORIA_REAL_SESSION:-}" = 1 ] || { echo "session.sh: not started by a login session; refusing" >&2; exit 1; }
[ -z "${ZORIA_TEST:-}" ] || { echo "session.sh: inside a test; refusing" >&2; exit 1; }
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
comp=${1:-}
case "$comp" in hyprland|wayfire) ;; *) echo "usage: session.sh hyprland|wayfire" >&2; exit 1 ;; esac
export ZORIA_COMPOSITOR=$comp QT_QPA_PLATFORMTHEME="$(sh "$root/scripts/qt-theme.sh")"      # kde when its platform theme is here (scripts/qt-theme.sh)
. "$root/scripts/session-common.sh"
zoria_bus "$0" "$@"
zoria_session_init || { echo "No display or already supervised" >&2; exit 1; }
# Preserve the stable roots, then move the shell (and what it starts) into the private profile shared by Hyprland and
# Wayfire: presets write their colours, terminal and fetch files there, never into the files KDE reads.
export ZORIA_BASE_CONFIG_HOME="${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
export ZORIA_BASE_STATE_HOME="${ZORIA_BASE_STATE_HOME:-${XDG_STATE_HOME:-$HOME/.local/state}}"
# what the shell left here under its earlier names (revish, zaiac) takes the name ZORIA, once (folders moved with a
# link left behind, marked parts re-marked)
sh "$root/scripts/rename-to-zoria.sh" >&2 || true
# Stock compositor autostart can bypass start-session.sh. Bootstrap only
# when missing here too, so a working desktop never waits on the compiler.
if [ ! -x "$root/bin/zoria-helper" ] && [ -w "$root" ]; then
    nice -n 10 sh "$root/scripts/build-helper.sh" --if-stale >&2 || true
fi
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-imaging.sh" --if-stale >/dev/null 2>&1 9>&- & )   # pictures (tools/imaging, Qt): no hurry
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-apps.sh" --if-stale --chosen >/dev/null 2>&1 9>&- & )      # the shell's own programs (tools/apps, Qt): no hurry either
XDG_CONFIG_HOME=$("$root/bin/zoria-helper" profile prepare "$comp") || exit 1
XDG_STATE_HOME=$("$root/bin/zoria-helper" profile state "$comp") || exit 1
export XDG_CONFIG_HOME XDG_STATE_HOME
# zsh does not read XDG_CONFIG_HOME: its files for this session are the generated ones in the profile (zoria-helper's zsh profile).
[ -r "$XDG_CONFIG_HOME/zsh/.zshrc" ] && export ZDOTDIR="$XDG_CONFIG_HOME/zsh"
# bash reads only your own ~/.bashrc; the preset's prompt comes in through PROMPT_COMMAND, which runs after it (zoria-helper's bash prompt).
[ -r "$XDG_CONFIG_HOME/zoria/bash-prompt.bash" ] && export PROMPT_COMMAND=". \"$XDG_CONFIG_HOME/zoria/bash-prompt.bash\""
# The keyring, the SSH agent, the portal files and the user-wide environment, as labwc-session.sh does them
qs_bin=$(zoria_qs_bin)
zoria_keyring 9>&-
zoria_ssh_agent 9>&-
zoria_portals "$comp"
# ZORIA's portal reads the profile's look and opens INDEX with its settings (names of its own: the profile stays session-local)
export ZORIA_PROFILE_STATE="$XDG_STATE_HOME" ZORIA_PROFILE_CONFIG="$XDG_CONFIG_HOME"
zoria_publish WAYLAND_DISPLAY DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE SSH_AUTH_SOCK GNOME_KEYRING_CONTROL \
    HYPRLAND_INSTANCE_SIGNATURE WAYFIRE_SOCKET XCURSOR_THEME XCURSOR_SIZE ZORIA_PROFILE_STATE ZORIA_PROFILE_CONFIG ZORIA_BASE_CONFIG_HOME ZORIA_BASE_STATE_HOME
systemctl --user --no-block start "$comp-session.target" >/dev/null 2>&1 || true
zoria_services                                   # where systemd is not: sound
for agent in /usr/lib/polkit-gnome/polkit-gnome-authentication-agent-1 /usr/lib/polkit-kde-authentication-agent-1; do
    if [ -x "$agent" ]; then start "$agent"; break; fi
done
"$root/bin/zoria-helper" displays restore-session || true
if command -v swayidle >/dev/null 2>&1; then
    start "$root/bin/zoria-helper" idle                # the idle supervisor (tools/helper/idle.cpp)
fi
"$root/bin/zoria-helper" apply firefox-remove >/dev/null 2>&1 || true     # what the former Firefox theming left (D33), once
# One shell only: restart it if it exits, stop when the compositor goes away.
# The shell's own icon theme (zoria-helper shell-icons) is read before every start: Qt takes its icon theme once per process.
# The desktop's own icon-theme settings are never touched. ZORIA_SUPERVISED tells the shell that it may quit to be restarted.
while zoria_session_alive; do
    icons=$("$root/bin/zoria-helper" shell-icons get 2>/dev/null)
    zoria_shell_started
    if [ -n "$icons" ]; then
        env "$ZORIA_QS_ENV" ZORIA_SUPERVISED=1 QS_ICON_THEME="$icons" "$qs_bin" -p "$root" 9>&- & shell_pid=$!
    else
        env "$ZORIA_QS_ENV" ZORIA_SUPERVISED=1 "$qs_bin" -p "$root" 9>&- & shell_pid=$!
    fi
    status=0
    wait "$shell_pid" || status=$?
    shell_pid=""
    zoria_session_alive || break
    zoria_shell_ended "$status"       # died at once, twice: the next start is in safe mode
    sleep 1
done
