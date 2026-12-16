# session-common.sh — what both session supervisors do the same way: the keyring, the SSH agent, the portals and the
# user-wide environment. scripts/session.sh (Hyprland, Wayfire) and scripts/labwc-session.sh source it; it is never run
# on its own. The two parts that touch your user-wide systemd (the SSH agent, publishing) refuse inside a test
# (REVISH_TEST); tests/portals_session.py runs the others in a private session, on a bus and a keyring of its own.
# Names here start with revish_ / _rv_: the supervisors' own variables are not touched.

# The shell's memory: Quickshell is built with jemalloc, which by default keeps freed pages in one arena per CPU for
# later. For a desktop shell that is most of what it holds: 630 -> 340 MB in a test session (2026-12-05) with one arena
# and pages given back at once. Only for the shell's own process (`env $REVISH_QS_ENV qs ...`), never the session's.
REVISH_QS_ENV="MALLOC_CONF=${REVISH_MALLOC_CONF:-narenas:1,dirty_decay_ms:0,muzzy_decay_ms:0}"

# The shell's name in process lists and in fastfetch: "Qs (ReviSH)" rather than "qs". The kernel names a process after
# the file it was started from, so the shell starts from a link of that name to qs in the runtime directory. Only the
# name changes: Qt's application name, the window app_id and `qs ipc` stay as they are. Without the link (no runtime
# directory, no qs on PATH), plain qs.
revish_qs_bin() {
    _rv_qs=$(command -v qs) || { echo qs; return; }
    _rv_dir="${XDG_RUNTIME_DIR:-}/revish"
    if [ -n "${XDG_RUNTIME_DIR:-}" ] && mkdir -p "$_rv_dir" 2>/dev/null \
        && ln -sfn "$_rv_qs" "$_rv_dir/Qs (ReviSH)" 2>/dev/null; then
        echo "$_rv_dir/Qs (ReviSH)"
    else
        echo qs
    fi
}

# Track the socket this supervisor started on. A rapid login can reuse both
# the display name and compositor executable before the old shell has exited.
revish_display_id() {
    stat -Lc '%d-%i' -- "$_rv_display" 2>/dev/null
}
revish_session_alive() {
    [ "$(revish_display_id)" = "$_rv_display_id" ] || return 1
    # A crashed compositor can leave the socket on disk. libwayland's
    # companion lock file records the server PID when it owns the socket.
    [ -z "$_rv_server" ] || kill -0 "$_rv_server" 2>/dev/null
}
revish_stop_children() {
    trap - EXIT INT TERM HUP
    for _rv_pid in $children ${shell_pid:-}; do kill "$_rv_pid" 2>/dev/null || :; done
    rm -f -- "$_rv_exit_file"
}
revish_session_init() {
    case "${WAYLAND_DISPLAY:-}" in
        '') return 1 ;;
        /*) _rv_display=$WAYLAND_DISPLAY ;;
        *) _rv_display="${XDG_RUNTIME_DIR:?}/$WAYLAND_DISPLAY" ;;
    esac
    _rv_display_id=$(revish_display_id) || return 1
    _rv_server=""
    if [ "${REVISH_COMPOSITOR:-}" = labwc ]; then
        _rv_server=${LABWC_PID:-}
    elif [ -r "$_rv_display.lock" ]; then
        read -r _rv_server < "$_rv_display.lock" || :
    fi
    case "$_rv_server" in ''|0|*[!0-9]*) _rv_server="" ;; esac
    _rv_exit_file="${XDG_RUNTIME_DIR:?}/revish-quick-exits-$_rv_display_id"
    # A supervisor owns this lock. Close fd 9 on the shell and background
    # services so applications that outlive the session cannot retain it.
    exec 9>"$XDG_RUNTIME_DIR/revish-session-$_rv_display_id.lock"
    flock -n 9 || return 1
    children=""
    shell_pid=""
    rm -f -- "$_rv_exit_file"
    trap revish_stop_children EXIT
    trap 'exit 0' INT TERM HUP
}
start() { "$@" 9>&- & children="$children $!"; }

# Safe mode (ROADMAP 35): a shell that dies right after it starts, twice in a row, is most likely broken by its own
# settings. The next start gets REVISH_SAFE=1: the shell then puts the settings aside, comes up on its defaults and says
# so (services/Settings.qml, modules/help/SafeNotice.qml). A run that lasts clears the count. The supervisors call
# revish_shell_started before each start and revish_shell_ended after each end.
revish_shell_started() { _rv_started=$(date +%s); }
revish_shell_ended() {
    _rv_file="${_rv_exit_file:-${XDG_RUNTIME_DIR:-/tmp}/revish-quick-exits}"
    # Qt.quit() after a theme change is a clean restart, even twice in 12 s.
    if [ "${1:-1}" -ne 0 ] && [ $(( $(date +%s) - ${_rv_started:-0} )) -lt "${REVISH_QUICK_EXIT:-12}" ]; then
        _rv_n=$(( $(cat "$_rv_file" 2>/dev/null || echo 0) + 1 ))
        echo "$_rv_n" > "$_rv_file"
    else
        _rv_n=0
        rm -f "$_rv_file"
    fi
    if [ "$_rv_n" -ge 2 ]; then REVISH_SAFE=1; else REVISH_SAFE=0; fi
    export REVISH_SAFE
}

# Keyring: SDDM's PAM (pam_gnome_keyring) normally has the daemon running and the login keyring unlocked; --start then
# only hands back its sockets and turns on the components. Started here from a TTY it is locked until the first prompt.
# It owns org.freedesktop.secrets (LOCKET, browsers, the Secret portal).
revish_keyring() {
    command -v gnome-keyring-daemon >/dev/null 2>&1 || return 0
    eval "$(gnome-keyring-daemon --start --components=pkcs11,secrets)"
    [ -n "${GNOME_KEYRING_CONTROL:-}" ] && export GNOME_KEYRING_CONTROL
    return 0
}

# gcr-ssh-agent, gnome-keyring's SSH agent since it dropped its own: a systemd --user socket at $XDG_RUNTIME_DIR/gcr/ssh.
# `enable --now` is a one-time opt-in, harmless when it is already on; without it SSH_AUTH_SOCK would point nowhere.
revish_ssh_agent() {
    [ -z "${REVISH_TEST:-}" ] || return 0
    command -v systemctl >/dev/null 2>&1 || return 0
    systemctl --user enable --now gcr-ssh-agent.socket >/dev/null 2>&1 || true
    systemctl --user is-active gcr-ssh-agent.socket >/dev/null 2>&1 && export SSH_AUTH_SOCK="$XDG_RUNTIME_DIR/gcr/ssh"
    return 0
}

# Portals: a user-wide portals.conf (KDE's "default=kde") would otherwise answer here too, with no screen sharing. A
# desktop-named file wins over it and is read by this desktop only: GTK's dialogs, wlr (or Hyprland's own, when it is
# installed) for screen sharing and screenshots, gnome-keyring for secrets. Written once; yours is never replaced.
# Usage: revish_portals hyprland|wayfire|labwc
revish_portals() {
    _rv_cast=wlr
    _rv_names=$1
    [ "$1" = hyprland ] && [ -e /usr/share/xdg-desktop-portal/portals/hyprland.portal ] && _rv_cast=hyprland
    [ "$1" = wayfire ] && _rv_names="wayfire wlroots"
    _rv_dir="$REVISH_BASE_CONFIG_HOME/xdg-desktop-portal"
    for _rv_name in $_rv_names; do
        [ -e "$_rv_dir/$_rv_name-portals.conf" ] && continue
        mkdir -p "$_rv_dir" && printf '[preferred]\ndefault=gtk\norg.freedesktop.impl.portal.ScreenCast=%s\norg.freedesktop.impl.portal.Screenshot=%s\norg.freedesktop.impl.portal.Secret=gnome-keyring\n' \
            "$_rv_cast" "$_rv_cast" > "$_rv_dir/$_rv_name-portals.conf"
    done
    return 0
}

# The user-wide systemd and D-Bus activation environment: what portals, the keyring's prompt and D-Bus-started
# applications see. Only the names given, and only those set (an unset one makes the whole call fail); appearance stays
# session-local, never XDG_CONFIG_HOME or the Qt theme. Then the portal and its backends are restarted if they run
# already: after a quick logout from KDE the same systemd --user lives on, and its portal would keep KDE's backends and
# its backends KDE's display. Usage: revish_publish NAME...
revish_publish() {
    [ -z "${REVISH_TEST:-}" ] || { echo "revish_publish: inside a test; refusing" >&2; return 1; }
    _rv_vars=""
    for _rv_v in "$@"; do
        eval "[ -n \"\${$_rv_v:-}\" ]" && _rv_vars="$_rv_vars $_rv_v"
    done
    # shellcheck disable=SC2086
    dbus-update-activation-environment --systemd $_rv_vars >/dev/null 2>&1 || true
    systemctl --user try-restart xdg-desktop-portal-gtk.service xdg-desktop-portal-wlr.service >/dev/null 2>&1 || true
    systemctl --user try-restart xdg-desktop-portal.service >/dev/null 2>&1 || true
    return 0
}
