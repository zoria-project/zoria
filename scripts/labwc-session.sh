#!/bin/sh
# Supervise only processes started by this session; never kill another desktop.
set -u
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
[ -n "${LABWC_PID:-}" ] || { echo "Start this session from labwc" >&2; exit 1; }
# like session.sh it publishes into your user's systemd and D-Bus environment: never inside a test (only a container's
# throwaway user may run it, tests/package_container.sh)
[ -z "${REVISH_TEST:-}" ] || { echo "labwc-session.sh: inside a test; refusing" >&2; exit 1; }
# Preserve stable roots before selecting the session profile (never recurse).
export REVISH_BASE_CONFIG_HOME="${REVISH_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
export REVISH_BASE_STATE_HOME="${REVISH_BASE_STATE_HOME:-${XDG_STATE_HOME:-$HOME/.local/state}}"
export REVISH_COMPOSITOR=labwc XDG_CURRENT_DESKTOP=labwc QT_QPA_PLATFORMTHEME="$(sh "$root/scripts/qt-theme.sh")"
# the helper (tools/helper, C++) prepares the profile below: built here when it is missing or its source is newer (only the
# changed files compile); a packaged ReviSH ships it built
[ -w "$root" ] && { nice -n 10 sh "$root/scripts/build-helper.sh" --if-stale >&2 || true; }
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-imaging.sh" --if-stale >/dev/null 2>&1 & )   # pictures (tools/imaging, Qt): no hurry
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-apps.sh" --if-stale >/dev/null 2>&1 & )      # the shell's own programs (tools/apps, Qt): no hurry either
XDG_CONFIG_HOME=$("$root/bin/revish-helper" profile prepare) || exit 1
XDG_STATE_HOME=$("$root/bin/revish-helper" profile state) || exit 1
export XDG_CONFIG_HOME XDG_STATE_HOME
# zsh does not read XDG_CONFIG_HOME: its files for this session are the generated ones in the profile (revish-helper's zsh profile).
[ -r "$XDG_CONFIG_HOME/zsh/.zshrc" ] && export ZDOTDIR="$XDG_CONFIG_HOME/zsh"
# bash reads only ~/.bashrc; the preset's prompt comes in through PROMPT_COMMAND, which runs after it (revish-helper's bash prompt).
[ -r "$XDG_CONFIG_HOME/revish/bash-prompt.bash" ] && export PROMPT_COMMAND=". \"$XDG_CONFIG_HOME/revish/bash-prompt.bash\""
# The keyring, the SSH agent, the portal files and the user-wide environment, as session.sh does them; published before
# labwc-session.target starts, so what it starts sees this display
. "$root/scripts/session-common.sh"
qs_bin=$(revish_qs_bin)
revish_keyring
revish_ssh_agent
revish_portals labwc
revish_publish WAYLAND_DISPLAY DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE SSH_AUTH_SOCK GNOME_KEYRING_CONTROL \
    XCURSOR_THEME XCURSOR_SIZE
systemctl --user --no-block start labwc-session.target >/dev/null 2>&1 || true
children=""
start() { "$@" & children="$children $!"; }
stop() {
    for pid in $children ${shell_pid:-}; do kill "$pid" 2>/dev/null || true; done
}
trap stop EXIT INT TERM
# built here, as you; again whenever its source is newer (a new mode, e.g. `watch` for the dock). A packaged ReviSH
# (/usr/share/revish, read-only) ships it built.
helper="$root/bin/revish-workspaces"
if [ ! -x "$helper" ] || [ "$root/integrations/labwc/workspaces.c" -nt "$helper" ]; then
    if [ -w "$root" ]; then sh "$root/scripts/build-labwc-tools.sh" || exit 1
    elif [ ! -x "$helper" ]; then echo "revish: $helper is missing and $root is read-only" >&2; exit 1; fi
fi
for agent in /usr/lib/polkit-gnome/polkit-gnome-authentication-agent-1 /usr/lib/polkit-kde-authentication-agent-1; do
    if [ -x "$agent" ]; then start "$agent"; break; fi
done
"$root/bin/revish-helper" displays restore-session || true
# swayidle handles logind lock requests as well as inactivity.
start "$root/bin/revish-helper" idle
"$root/bin/revish-helper" apply firefox-remove >/dev/null 2>&1 || true     # what the former Firefox theming left (D33), once
while kill -0 "$LABWC_PID" 2>/dev/null; do
    revish_shell_started
    env "$REVISH_QS_ENV" "$qs_bin" -p "$root" & shell_pid=$!
    wait "$shell_pid"
    revish_shell_ended                 # died at once, twice: the next start is in safe mode
    sleep 1
done
