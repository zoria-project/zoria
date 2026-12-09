#!/bin/sh
# In-session supervisor for hyprland and wayfire (the labwc one is scripts/labwc-session.sh).
# Starts only what this session owns; never kills another desktop. Usage: session.sh hyprland|wayfire
set -u
# Only a login session may start this: the ReviSH login entry (start-session.sh) or the autostart line ReviSH writes into
# the stock Hyprland / Wayfire configuration; both set REVISH_REAL_SESSION=1. This script edits the user-wide systemd and
# D-Bus activation environment, so it must never run inside a test (tests/privatewl.py sets REVISH_TEST) or twice.
[ "${REVISH_REAL_SESSION:-}" = 1 ] || { echo "session.sh: not started by a login session; refusing" >&2; exit 1; }
[ -z "${REVISH_TEST:-}" ] || { echo "session.sh: inside a test; refusing" >&2; exit 1; }
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
comp=${1:-}
case "$comp" in hyprland|wayfire) ;; *) echo "usage: session.sh hyprland|wayfire" >&2; exit 1 ;; esac
# One supervisor per display, even when both the ReviSH session file and the stock config start it.
exec 9>"${XDG_RUNTIME_DIR:-/tmp}/revish-session-${WAYLAND_DISPLAY:-none}.lock"
flock -n 9 || { echo "session.sh: already running on ${WAYLAND_DISPLAY:-?}" >&2; exit 0; }
export REVISH_COMPOSITOR=$comp QT_QPA_PLATFORMTHEME="$(sh "$root/scripts/qt-theme.sh")"      # kde when its platform theme is here (scripts/qt-theme.sh)
# Preserve the stable roots, then move the shell (and what it starts) into the private profile shared by Hyprland and
# Wayfire: presets write their colours, terminal and fetch files there, never into the files KDE reads.
export REVISH_BASE_CONFIG_HOME="${REVISH_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
export REVISH_BASE_STATE_HOME="${REVISH_BASE_STATE_HOME:-${XDG_STATE_HOME:-$HOME/.local/state}}"
# the helper (tools/helper, C++) prepares the profile below: built here when it is missing or its source is newer (only the
# changed files compile); a packaged ReviSH ships it built
[ -w "$root" ] && { nice -n 10 sh "$root/scripts/build-helper.sh" --if-stale >&2 || true; }
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-imaging.sh" --if-stale >/dev/null 2>&1 & )   # pictures (tools/imaging, Qt): no hurry
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-apps.sh" --if-stale >/dev/null 2>&1 & )      # the shell's own programs (tools/apps, Qt): no hurry either
XDG_CONFIG_HOME=$("$root/bin/revish-helper" profile prepare "$comp") || exit 1
XDG_STATE_HOME=$("$root/bin/revish-helper" profile state "$comp") || exit 1
export XDG_CONFIG_HOME XDG_STATE_HOME
# zsh does not read XDG_CONFIG_HOME: its files for this session are the generated ones in the profile (revish-helper's zsh profile).
[ -r "$XDG_CONFIG_HOME/zsh/.zshrc" ] && export ZDOTDIR="$XDG_CONFIG_HOME/zsh"
# bash reads only your own ~/.bashrc; the preset's prompt comes in through PROMPT_COMMAND, which runs after it (revish-helper's bash prompt).
[ -r "$XDG_CONFIG_HOME/revish/bash-prompt.bash" ] && export PROMPT_COMMAND=". \"$XDG_CONFIG_HOME/revish/bash-prompt.bash\""
# The keyring, the SSH agent, the portal files and the user-wide environment, as labwc-session.sh does them
. "$root/scripts/session-common.sh"
qs_bin=$(revish_qs_bin)
revish_keyring
revish_ssh_agent
revish_portals "$comp"
revish_publish WAYLAND_DISPLAY DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE SSH_AUTH_SOCK GNOME_KEYRING_CONTROL \
    HYPRLAND_INSTANCE_SIGNATURE WAYFIRE_SOCKET XCURSOR_THEME XCURSOR_SIZE
systemctl --user --no-block start "$comp-session.target" >/dev/null 2>&1 || true
children=""
start() { "$@" & children="$children $!"; }
stop() {
    for pid in $children ${shell_pid:-}; do kill "$pid" 2>/dev/null || true; done
}
trap stop EXIT INT TERM
for agent in /usr/lib/polkit-gnome/polkit-gnome-authentication-agent-1 /usr/lib/polkit-kde-authentication-agent-1; do
    if [ -x "$agent" ]; then start "$agent"; break; fi
done
"$root/bin/revish-helper" displays restore-session || true
if command -v swayidle >/dev/null 2>&1; then
    start "$root/bin/revish-helper" idle                # the idle supervisor (tools/helper/idle.cpp)
fi
"$root/bin/revish-helper" apply firefox-remove >/dev/null 2>&1 || true     # what the former Firefox theming left (D33), once
# One shell only: restart it if it exits, stop when the compositor goes away.
alive() {
    case "$comp" in
        hyprland) [ -n "${HYPRLAND_INSTANCE_SIGNATURE:-}" ] && pgrep -u "$(id -u)" -x Hyprland >/dev/null ;;
        wayfire) [ -n "${WAYFIRE_SOCKET:-}" ] && [ -S "$WAYFIRE_SOCKET" ] ;;
    esac
}
# The shell's own icon theme (revish-helper shell-icons) is read before every start: Qt takes its icon theme once per process.
# The desktop's own icon-theme settings are never touched. REVISH_SUPERVISED tells the shell that it may quit to be restarted.
while alive; do
    icons=$("$root/bin/revish-helper" shell-icons get 2>/dev/null)
    revish_shell_started
    if [ -n "$icons" ]; then
        env "$REVISH_QS_ENV" REVISH_SUPERVISED=1 QS_ICON_THEME="$icons" "$qs_bin" -p "$root" & shell_pid=$!
    else
        env "$REVISH_QS_ENV" REVISH_SUPERVISED=1 "$qs_bin" -p "$root" & shell_pid=$!
    fi
    wait "$shell_pid"
    revish_shell_ended                 # died at once, twice: the next start is in safe mode
    sleep 1
done
