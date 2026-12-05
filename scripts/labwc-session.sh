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
export REVISH_COMPOSITOR=labwc XDG_CURRENT_DESKTOP=labwc QT_QPA_PLATFORMTHEME=qt6ct
# the helper (tools/helper, C++) prepares the profile below: built here when it is missing or its source is newer (only the
# changed files compile); a packaged ReviSH ships it built
[ -w "$root" ] && { nice -n 10 sh "$root/scripts/build-helper.sh" --if-stale >&2 || true; }
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-imaging.sh" --if-stale >/dev/null 2>&1 & )   # pictures (tools/imaging, Qt): no hurry
[ -w "$root" ] && ( nice -n 19 sh "$root/scripts/build-apps.sh" --if-stale >/dev/null 2>&1 & )      # DRAGNET, GLOAM (tools/apps, Qt): no hurry either
XDG_CONFIG_HOME=$("$root/bin/revish-helper" profile prepare) || exit 1
XDG_STATE_HOME=$("$root/bin/revish-helper" profile state) || exit 1
export XDG_CONFIG_HOME XDG_STATE_HOME
# zsh does not read XDG_CONFIG_HOME: its files for this session are the generated ones in the profile (revish-helper's zsh profile).
[ -r "$XDG_CONFIG_HOME/zsh/.zshrc" ] && export ZDOTDIR="$XDG_CONFIG_HOME/zsh"
# bash reads only ~/.bashrc; the preset's prompt comes in through PROMPT_COMMAND, which runs after it (revish-helper's bash prompt).
[ -r "$XDG_CONFIG_HOME/revish/bash-prompt.bash" ] && export PROMPT_COMMAND=". \"$XDG_CONFIG_HOME/revish/bash-prompt.bash\""
if command -v gnome-keyring-daemon >/dev/null 2>&1; then
    # PAM (pam_gnome_keyring) commonly already has one running with pkcs11,secrets;
    # --start against it just returns those same socket paths. This build (50.0)
    # has no ssh-agent component at all -- upstream dropped it in favour of
    # gcr-ssh-agent, wired up separately below.
    eval "$(gnome-keyring-daemon --start --components=pkcs11,secrets)"
fi
# gcr-ssh-agent is gnome-keyring's ssh-agent replacement: a systemd --user socket
# at $XDG_RUNTIME_DIR/gcr/ssh, socket-activated. `systemctl enable --now` is a
# one-time opt-in (harmless if already enabled); without it SSH_AUTH_SOCK would
# point nowhere.
if command -v systemctl >/dev/null 2>&1; then
    systemctl --user enable --now gcr-ssh-agent.socket >/dev/null 2>&1 || true
    if systemctl --user is-active gcr-ssh-agent.socket >/dev/null 2>&1; then
        export SSH_AUTH_SOCK="$XDG_RUNTIME_DIR/gcr/ssh"
    fi
fi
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
# Appearance is session-local. Never publish its XDG_CONFIG_HOME or Qt theme
# into the user-wide activation environment shared with other desktops.
dbus-update-activation-environment --systemd WAYLAND_DISPLAY XDG_CURRENT_DESKTOP SSH_AUTH_SOCK >/dev/null 2>&1 || true
for agent in /usr/lib/polkit-gnome/polkit-gnome-authentication-agent-1 /usr/lib/polkit-kde-authentication-agent-1; do
    if [ -x "$agent" ]; then start "$agent"; break; fi
done
"$root/bin/revish-helper" displays restore-session || true
# swayidle handles logind lock requests as well as inactivity.
start "$root/bin/revish-helper" idle
"$root/bin/revish-helper" apply firefox-remove >/dev/null 2>&1 || true     # what the former Firefox theming left (D33), once
while kill -0 "$LABWC_PID" 2>/dev/null; do
    qs -p "$root" & shell_pid=$!
    wait "$shell_pid"
    sleep 1
done
