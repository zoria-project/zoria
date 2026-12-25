#!/bin/sh
# Supervise only processes started by this session; never kill another desktop.
set -u
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
[ -n "${ZORIA_BASE_STATE_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_STATE_HOME:-}" "${ZAIAC_BASE_STATE_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_STATE_HOME=$_w; break ;; esac; done
[ -n "${ZORIA_COMPOSITOR:-}${ZORIA_TEST:-}" ] || { ZORIA_COMPOSITOR=${REVISH_COMPOSITOR:-${ZAIAC_COMPOSITOR:-}}; [ -n "$ZORIA_COMPOSITOR" ] || unset ZORIA_COMPOSITOR; }
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
[ -n "${LABWC_PID:-}" ] || { echo "Start this session from labwc" >&2; exit 1; }
# like session.sh it publishes into your user's systemd and D-Bus environment: never inside a test (only a container's
# throwaway user may run it, tests/package_container.sh)
[ -z "${ZORIA_TEST:-}" ] || { echo "labwc-session.sh: inside a test; refusing" >&2; exit 1; }
export ZORIA_COMPOSITOR=labwc                    # before the session is taken: it is labwc that has to stay alive
. "$root/scripts/session-common.sh"
zoria_bus "$0" "$@"
zoria_session_init || { echo "No display or already supervised" >&2; exit 1; }
# Preserve stable roots before selecting the session profile (never recurse).
export ZORIA_BASE_CONFIG_HOME="${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
export ZORIA_BASE_STATE_HOME="${ZORIA_BASE_STATE_HOME:-${XDG_STATE_HOME:-$HOME/.local/state}}"
# what the shell left here under its earlier names (revish, zaiac) takes the name ZORIA, once (folders moved with a
# link left behind, marked parts re-marked)
sh "$root/scripts/rename-to-zoria.sh" >&2 || true
export ZORIA_COMPOSITOR=labwc XDG_CURRENT_DESKTOP=labwc QT_QPA_PLATFORMTHEME="$(sh "$root/scripts/qt-theme.sh")"
# the helper (tools/helper, C++) prepares the profile below: built here when it is missing or its source is newer (only the
# changed files compile); a packaged ZORIA ships it built
[ -w "$root" ] && { nice -n 10 sh "$root/scripts/build-helper.sh" --if-stale >&2 || true; }
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-imaging.sh" --if-stale >/dev/null 2>&1 9>&- & )   # pictures (tools/imaging, Qt): no hurry
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-apps.sh" --if-stale --chosen >/dev/null 2>&1 9>&- & )      # the shell's own programs (tools/apps, Qt): no hurry either
XDG_CONFIG_HOME=$("$root/bin/zoria-helper" profile prepare) || exit 1
XDG_STATE_HOME=$("$root/bin/zoria-helper" profile state) || exit 1
export XDG_CONFIG_HOME XDG_STATE_HOME
# zsh does not read XDG_CONFIG_HOME: its files for this session are the generated ones in the profile (zoria-helper's zsh profile).
[ -r "$XDG_CONFIG_HOME/zsh/.zshrc" ] && export ZDOTDIR="$XDG_CONFIG_HOME/zsh"
# bash reads only ~/.bashrc; the preset's prompt comes in through PROMPT_COMMAND, which runs after it (zoria-helper's bash prompt).
[ -r "$XDG_CONFIG_HOME/zoria/bash-prompt.bash" ] && export PROMPT_COMMAND=". \"$XDG_CONFIG_HOME/zoria/bash-prompt.bash\""
# The keyring, the SSH agent, the portal files and the user-wide environment, as session.sh does them; published before
# labwc-session.target starts, so what it starts sees this display
qs_bin=$(zoria_qs_bin)
zoria_keyring 9>&-
zoria_ssh_agent 9>&-
zoria_portals labwc
# ZORIA's portal reads the profile's look and opens INDEX with its settings (names of its own: the profile stays session-local)
export ZORIA_PROFILE_STATE="$XDG_STATE_HOME" ZORIA_PROFILE_CONFIG="$XDG_CONFIG_HOME"
zoria_publish WAYLAND_DISPLAY DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE SSH_AUTH_SOCK GNOME_KEYRING_CONTROL \
    XCURSOR_THEME XCURSOR_SIZE ZORIA_PROFILE_STATE ZORIA_PROFILE_CONFIG ZORIA_BASE_CONFIG_HOME ZORIA_BASE_STATE_HOME
systemctl --user --no-block start labwc-session.target >/dev/null 2>&1 || true
zoria_services                                   # where systemd is not: sound
# built here, as you; again whenever its source is newer (a new mode, e.g. `watch` for the dock). A packaged ZORIA
# (/usr/share/zoria, read-only) ships it built.
helper="$root/bin/zoria-workspaces"
if [ ! -x "$helper" ] || [ "$root/integrations/labwc/workspaces.c" -nt "$helper" ]; then
    if [ -w "$root" ]; then sh "$root/scripts/build-labwc-tools.sh" || exit 1
    elif [ ! -x "$helper" ]; then echo "zoria: $helper is missing and $root is read-only" >&2; exit 1; fi
fi
for agent in /usr/lib/polkit-gnome/polkit-gnome-authentication-agent-1 /usr/lib/polkit-kde-authentication-agent-1; do
    if [ -x "$agent" ]; then start "$agent"; break; fi
done
"$root/bin/zoria-helper" displays restore-session || true
# swayidle handles logind lock requests as well as inactivity.
start "$root/bin/zoria-helper" idle
"$root/bin/zoria-helper" apply firefox-remove >/dev/null 2>&1 || true     # what the former Firefox theming left (D33), once
while zoria_session_alive; do
    zoria_shell_started
    env "$ZORIA_QS_ENV" "$qs_bin" -p "$root" 9>&- & shell_pid=$!
    status=0
    wait "$shell_pid" || status=$?
    shell_pid=""
    zoria_session_alive || break
    zoria_shell_ended "$status"       # died at once, twice: the next start is in safe mode
    sleep 1
done
