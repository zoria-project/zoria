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
export REVISH_COMPOSITOR=$comp QT_QPA_PLATFORMTHEME=qt6ct
# Preserve the stable roots, then move the shell (and what it starts) into the private profile shared by Hyprland and
# Wayfire: presets write their colours, terminal and fetch files there, never into the files KDE reads.
export REVISH_BASE_CONFIG_HOME="${REVISH_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
export REVISH_BASE_STATE_HOME="${REVISH_BASE_STATE_HOME:-${XDG_STATE_HOME:-$HOME/.local/state}}"
# the helper (tools/helper, C++) prepares the profile below: built here when it is missing or its source is newer (only the
# changed files compile); a packaged ReviSH ships it built
[ -w "$root" ] && { nice -n 10 sh "$root/scripts/build-helper.sh" --if-stale >&2 || true; }
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-imaging.sh" --if-stale >/dev/null 2>&1 & )   # pictures (tools/imaging, Qt): no hurry
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-apps.sh" --if-stale >/dev/null 2>&1 & )      # DRAGNET, GLOAM (tools/apps, Qt): no hurry either
XDG_CONFIG_HOME=$("$root/bin/revish-helper" profile prepare "$comp") || exit 1
XDG_STATE_HOME=$("$root/bin/revish-helper" profile state "$comp") || exit 1
export XDG_CONFIG_HOME XDG_STATE_HOME
# zsh does not read XDG_CONFIG_HOME: its files for this session are the generated ones in the profile (revish-helper's zsh profile).
[ -r "$XDG_CONFIG_HOME/zsh/.zshrc" ] && export ZDOTDIR="$XDG_CONFIG_HOME/zsh"
# bash reads only your own ~/.bashrc; the preset's prompt comes in through PROMPT_COMMAND, which runs after it (revish-helper's bash prompt).
[ -r "$XDG_CONFIG_HOME/revish/bash-prompt.bash" ] && export PROMPT_COMMAND=". \"$XDG_CONFIG_HOME/revish/bash-prompt.bash\""
# Keyring: SDDM's PAM (pam_gnome_keyring) normally has the daemon running and the login keyring unlocked; --start then
# only returns its sockets. Started here from a TTY it is locked until the first prompt. It owns org.freedesktop.secrets.
if command -v gnome-keyring-daemon >/dev/null 2>&1; then
    eval "$(gnome-keyring-daemon --start --components=pkcs11,secrets)"
    [ -n "${GNOME_KEYRING_CONTROL:-}" ] && export GNOME_KEYRING_CONTROL
fi
if command -v systemctl >/dev/null 2>&1; then
    systemctl --user enable --now gcr-ssh-agent.socket >/dev/null 2>&1 || true
    systemctl --user is-active gcr-ssh-agent.socket >/dev/null 2>&1 && export SSH_AUTH_SOCK="$XDG_RUNTIME_DIR/gcr/ssh"
fi
# Portals: a user-wide portals.conf (KDE's "default=kde") would otherwise answer here too, with no screen sharing. A
# desktop-named file wins over it and is read by this desktop only. Written once; yours is never replaced.
pd="$REVISH_BASE_CONFIG_HOME/xdg-desktop-portal"
cast=wlr; [ "$comp" = hyprland ] && [ -e /usr/share/xdg-desktop-portal/portals/hyprland.portal ] && cast=hyprland
for name in "$comp" $([ "$comp" = wayfire ] && echo wlroots); do
    [ -e "$pd/$name-portals.conf" ] && continue
    mkdir -p "$pd" && printf '[preferred]\ndefault=gtk\norg.freedesktop.impl.portal.ScreenCast=%s\norg.freedesktop.impl.portal.Screenshot=%s\norg.freedesktop.impl.portal.Secret=gnome-keyring\n' "$cast" "$cast" > "$pd/$name-portals.conf"
done
# The user-wide systemd and D-Bus environment: what portals, the keyring prompt and D-Bus-activated applications see.
vars=""
for v in WAYLAND_DISPLAY DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE SSH_AUTH_SOCK GNOME_KEYRING_CONTROL \
    HYPRLAND_INSTANCE_SIGNATURE WAYFIRE_SOCKET XCURSOR_THEME XCURSOR_SIZE; do
    eval "[ -n \"\${$v:-}\" ]" && vars="$vars $v"          # an unset name makes the whole call fail
done
# shellcheck disable=SC2086
dbus-update-activation-environment --systemd $vars >/dev/null 2>&1 || true
# A portal that started before this (with another desktop's backends) is restarted so it reads the right file.
systemctl --user try-restart xdg-desktop-portal.service >/dev/null 2>&1 || true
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
    if [ -n "$icons" ]; then
        env REVISH_SUPERVISED=1 QS_ICON_THEME="$icons" qs -p "$root" & shell_pid=$!
    else
        env REVISH_SUPERVISED=1 qs -p "$root" & shell_pid=$!
    fi
    wait "$shell_pid"
    sleep 1
done
