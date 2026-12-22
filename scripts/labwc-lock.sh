#!/bin/sh
# Lock the session: the shell's own lock when the preset has one (GHOST's identity scan, PRESETS D44,
# services/ShellLock.qml), else hyprlock with the preset's generated look (zoria-helper's lock screen; a plain one until
# it exists). Super+L, the idle lock and the lock before sleep all come here.
#
# Never a second hyprlock while one runs (idle lock, then the lock before sleep; Meta+L on top of it): hyprlock opens its
# PAM conversation as soon as it starts, and one that cannot take the lock ends it unanswered, which PAM counts as a
# failed login. Three of those and pam_faillock locks the account for ten minutes: the right password is refused too.
# (The shell's lock starts PAM only when Enter is pressed, with the password typed.)
set -eu
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
pgrep -u "$(id -u)" -x hyprlock >/dev/null 2>&1 && exit 0
# The shell first: "true" means it took the lock. Then wait until the compositor confirms it (before sleep that matters),
# or the shell lets go of a lock that was never confirmed; then, or when the shell is not there, hyprlock.
if command -v qs >/dev/null 2>&1 && [ "$(timeout 3 qs -p "$here" ipc call lock now 2>/dev/null || true)" = true ]; then
    i=0
    while [ "$i" -lt 60 ]; do
        s=$(timeout 2 qs -p "$here" ipc call lock state 2>/dev/null || true)
        case "$s" in *'"secure":true'*) exit 0 ;; *'"gaveUp":true'*) break ;; esac
        i=$((i + 1))
        sleep 0.1
    done
fi
cfg="${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}/zoria/hyprlock.conf"
face="${cfg%.conf}-face.conf"                                         # with your picture, while there is one (scripts/avatar.sh lockface)
[ -s "$face" ] && [ -s "${cfg%/*}/lock-face.png" ] && cfg=$face
[ -f "$cfg" ] || cfg="$here/integrations/labwc/hyprlock.conf"       # every session uses the preset's lock screen once it exists
exec hyprlock -c "$cfg"
