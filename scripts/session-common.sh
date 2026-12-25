# session-common.sh — what both session supervisors do the same way: the keyring, the SSH agent, the portals and the
# user-wide environment. scripts/session.sh (Hyprland, Wayfire) and scripts/labwc-session.sh source it; it is never run
# on its own. The parts that touch your user-wide systemd (the SSH agent, publishing) or start
# sound where there is none refuse inside a test
# (ZORIA_TEST); tests/portals_session.py runs the others in a private session, on a bus and a keyring of its own.
# Names here start with zoria_ / _rv_: the supervisors' own variables are not touched.

# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
[ -n "${ZORIA_COMPOSITOR:-}${ZORIA_TEST:-}" ] || { ZORIA_COMPOSITOR=${REVISH_COMPOSITOR:-${ZAIAC_COMPOSITOR:-}}; [ -n "$ZORIA_COMPOSITOR" ] || unset ZORIA_COMPOSITOR; }
[ -n "${ZORIA_SAFE:-}${ZORIA_TEST:-}" ] || { ZORIA_SAFE=${REVISH_SAFE:-${ZAIAC_SAFE:-}}; [ -n "$ZORIA_SAFE" ] || unset ZORIA_SAFE; }

# The shell's memory: Quickshell is built with jemalloc, which by default keeps freed pages in one arena per CPU for
# later. For a desktop shell that is most of what it holds: 630 -> 340 MB in a test session (2026-12-05) with one arena
# and pages given back at once. Only for the shell's own process (`env $ZORIA_QS_ENV qs ...`), never the session's.
ZORIA_QS_ENV="MALLOC_CONF=${ZORIA_MALLOC_CONF:-narenas:1,dirty_decay_ms:0,muzzy_decay_ms:0}"

# The shell's name in process lists and in fastfetch: "Qs (ZORIA)" rather than "qs". The kernel names a process after
# the file it was started from, so the shell starts from a link of that name to qs in the runtime directory. Only the
# name changes: Qt's application name, the window app_id and `qs ipc` stay as they are. Without the link (no runtime
# directory, no qs on PATH), plain qs.
zoria_qs_bin() {
    _rv_qs=$(command -v qs) || { echo qs; return; }
    _rv_dir="${XDG_RUNTIME_DIR:-}/zoria-shell"      # not …/zoria: that is where zoriafs mounts the desktop
    if [ -n "${XDG_RUNTIME_DIR:-}" ] && mkdir -p "$_rv_dir" 2>/dev/null \
        && ln -sfn "$_rv_qs" "$_rv_dir/Qs (ZORIA)" 2>/dev/null; then
        echo "$_rv_dir/Qs (ZORIA)"
    else
        echo qs
    fi
}

# Track the socket this supervisor started on. A rapid login can reuse both
# the display name and compositor executable before the old shell has exited.
zoria_display_id() {
    stat -Lc '%d-%i' -- "$_rv_display" 2>/dev/null
}
zoria_session_alive() {
    [ "$(zoria_display_id)" = "$_rv_display_id" ] || return 1
    # A crashed compositor can leave the socket on disk. libwayland's
    # companion lock file records the server PID when it owns the socket.
    [ -z "$_rv_server" ] || kill -0 "$_rv_server" 2>/dev/null
}
zoria_stop_children() {
    trap - EXIT INT TERM HUP
    for _rv_pid in $children ${shell_pid:-}; do kill "$_rv_pid" 2>/dev/null || :; done
    rm -f -- "$_rv_exit_file"
}
zoria_session_init() {
    case "${WAYLAND_DISPLAY:-}" in
        '') return 1 ;;
        /*) _rv_display=$WAYLAND_DISPLAY ;;
        *) _rv_display="${XDG_RUNTIME_DIR:?}/$WAYLAND_DISPLAY" ;;
    esac
    _rv_display_id=$(zoria_display_id) || return 1
    _rv_server=""
    if [ "${ZORIA_COMPOSITOR:-}" = labwc ]; then
        _rv_server=${LABWC_PID:-}
    elif [ -r "$_rv_display.lock" ]; then
        read -r _rv_server < "$_rv_display.lock" || :
    fi
    case "$_rv_server" in ''|0|*[!0-9]*) _rv_server="" ;; esac
    _rv_exit_file="${XDG_RUNTIME_DIR:?}/zoria-quick-exits-$_rv_display_id"
    # A supervisor owns this lock. Close fd 9 on the shell and background
    # services so applications that outlive the session cannot retain it.
    exec 9>"$XDG_RUNTIME_DIR/zoria-session-$_rv_display_id.lock"
    flock -n 9 || return 1
    children=""
    shell_pid=""
    rm -f -- "$_rv_exit_file"
    trap zoria_stop_children EXIT
    trap 'exit 0' INT TERM HUP
}
start() { "$@" 9>&- & children="$children $!"; }

# Safe mode (ROADMAP 35): a shell that dies right after it starts, twice in a row, is most likely broken by its own
# settings. The next start gets ZORIA_SAFE=1: the shell then puts the settings aside, comes up on its defaults and says
# so (services/Settings.qml, modules/help/SafeNotice.qml). A run that lasts clears the count. The supervisors call
# zoria_shell_started before each start and zoria_shell_ended after each end.
zoria_shell_started() { _rv_started=$(date +%s); }
zoria_shell_ended() {
    _rv_file="${_rv_exit_file:-${XDG_RUNTIME_DIR:-/tmp}/zoria-quick-exits}"
    # Qt.quit() after a theme change is a clean restart, even twice in 12 s.
    if [ "${1:-1}" -ne 0 ] && [ $(( $(date +%s) - ${_rv_started:-0} )) -lt "${ZORIA_QUICK_EXIT:-12}" ]; then
        _rv_n=$(( $(cat "$_rv_file" 2>/dev/null || echo 0) + 1 ))
        echo "$_rv_n" > "$_rv_file"
    else
        _rv_n=0
        rm -f "$_rv_file"
    fi
    if [ "$_rv_n" -ge 2 ]; then ZORIA_SAFE=1; else ZORIA_SAFE=0; fi
    export ZORIA_SAFE
}

# Whether systemd starts this machine; OpenRC and others have no systemd --user, so the session does its part itself.
# ZORIA_INIT=openrc says so in the tests.
zoria_systemd() { case "${ZORIA_INIT:-}" in systemd) ;; "") [ -d /run/systemd/system ] ;; *) return 1 ;; esac; }

# A session bus: systemd --user brings one, elsewhere the login may have none. Then the supervisor starts again inside one
# of its own, which ends with it. Usage: zoria_bus "$0" "$@", before anything else.
zoria_bus() {
    [ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ] && [ ! -S "${XDG_RUNTIME_DIR:-/-}/bus" ] || return 0
    command -v dbus-run-session >/dev/null 2>&1 || { echo "ZORIA: no session bus and no dbus-run-session to start one" >&2; return 0; }
    exec dbus-run-session -- sh "$@"
}

# What systemd --user would have started: PipeWire. Never in a test.
zoria_services() {
    [ -z "${ZORIA_TEST:-}" ] || return 0
    zoria_systemd && return 0
    sh "$root/scripts/audio-start.sh" >/dev/null 2>&1 9>&- || true
}

# Keyring: SDDM's PAM (pam_gnome_keyring) normally has the daemon running and the login keyring unlocked; --start then
# only hands back its sockets and turns on the components. Started here from a TTY it is locked until the first prompt.
# It owns org.freedesktop.secrets (LOCKET, browsers, the Secret portal).
zoria_keyring() {
    command -v gnome-keyring-daemon >/dev/null 2>&1 || return 0
    # LOCKET as the keyring (its own switch wrote that file): without systemd its drop-in is not read, so the part it
    # answers for is left out here
    _rv_parts=pkcs11,secrets
    zoria_systemd || ! grep -qs "# made by LOCKET" "${XDG_DATA_HOME:-$HOME/.local/share}/dbus-1/services/org.freedesktop.secrets.service" || _rv_parts=pkcs11
    eval "$(gnome-keyring-daemon --start --components=$_rv_parts)"
    [ -n "${GNOME_KEYRING_CONTROL:-}" ] && export GNOME_KEYRING_CONTROL
    return 0
}

# gcr-ssh-agent, gnome-keyring's SSH agent since it dropped its own: a systemd --user socket at $XDG_RUNTIME_DIR/gcr/ssh.
# `enable --now` is a one-time opt-in, harmless when it is already on; without it SSH_AUTH_SOCK would point nowhere.
zoria_ssh_agent() {
    [ -z "${ZORIA_TEST:-}" ] || return 0
    if ! zoria_systemd; then                                    # the agent itself, on the same socket
        [ -z "${SSH_AUTH_SOCK:-}" ] || return 0
        for _rv_a in /usr/lib/gcr-ssh-agent /usr/libexec/gcr-ssh-agent /usr/lib64/gcr-ssh-agent; do
            [ -x "$_rv_a" ] && mkdir -p "$XDG_RUNTIME_DIR/gcr" || continue
            start "$_rv_a" "$XDG_RUNTIME_DIR/gcr"
            export SSH_AUTH_SOCK="$XDG_RUNTIME_DIR/gcr/ssh"
            return 0
        done
        return 0
    fi
    command -v systemctl >/dev/null 2>&1 || return 0
    systemctl --user enable --now gcr-ssh-agent.socket >/dev/null 2>&1 || true
    systemctl --user is-active gcr-ssh-agent.socket >/dev/null 2>&1 && export SSH_AUTH_SOCK="$XDG_RUNTIME_DIR/gcr/ssh"
    return 0
}

# Portals: a user-wide portals.conf (KDE's "default=kde") would otherwise answer here too, with no screen sharing. A
# desktop-named file wins over it and is read by this desktop only: GTK's dialogs, wlr (or Hyprland's own, when it is
# installed) for screen sharing and screenshots, gnome-keyring for secrets, and ZORIA's own portal when it is installed
# (ROADMAP 204: the preset's dark or light and accent for every app, INDEX as the file chooser; GTK's behind it).
# Written when missing, and rewritten while it is still ZORIA's: its first line, or what earlier ZORIAs wrote (with
# the stopgap "FileChooser=index" line or without). One of your own, or one whose first line you took out, is never
# replaced. Usage: zoria_portals hyprland|wayfire|labwc
zoria_portals() {
    _rv_cast=wlr
    _rv_names=$1
    [ "$1" = hyprland ] && [ -e /usr/share/xdg-desktop-portal/portals/hyprland.portal ] && _rv_cast=hyprland
    [ "$1" = wayfire ] && _rv_names="wayfire wlroots"
    _rv_dir="$ZORIA_BASE_CONFIG_HOME/xdg-desktop-portal"
    _rv_old=$(printf '[preferred]\ndefault=gtk\norg.freedesktop.impl.portal.ScreenCast=%s\norg.freedesktop.impl.portal.Screenshot=%s\norg.freedesktop.impl.portal.Secret=gnome-keyring' "$_rv_cast" "$_rv_cast")
    _rv_own=""
    [ -e "${ZORIA_PORTAL_FILE:-/usr/share/xdg-desktop-portal/portals/zoria.portal}" ] &&
        _rv_own='org.freedesktop.impl.portal.Settings=zoria;gtk\norg.freedesktop.impl.portal.FileChooser=zoria;gtk\norg.freedesktop.impl.portal.AppChooser=zoria;gtk\norg.freedesktop.impl.portal.Access=zoria;gtk\norg.freedesktop.impl.portal.Account=zoria;gtk\norg.freedesktop.impl.portal.Inhibit=zoria;gtk\n'
    # screens: ZORIA asks (which screen, by whom; what a picture is of), wlr shares. Hyprland's own portal asks by itself
    # -- when the installed portal can: a checkout newer than the package would else name a chooser that answers nothing,
    # and no screen could be shared
    if [ -n "$_rv_own" ] && [ "$_rv_cast" = wlr ] &&
        grep -q 'portal\.ScreenCast' "${ZORIA_PORTAL_FILE:-/usr/share/xdg-desktop-portal/portals/zoria.portal}"; then
        _rv_cast="zoria;wlr"
        zoria_screen_question
    else                                                       # the package went back or went away: its question goes too
        for _rv_f in "$ZORIA_BASE_CONFIG_HOME"/xdg-desktop-portal-wlr/*; do
            [ -f "$_rv_f" ] && head -n 1 "$_rv_f" | grep -q "^# ZORIA's question" && rm -f "$_rv_f"
        done
    fi
    for _rv_name in $_rv_names; do
        _rv_f="$_rv_dir/$_rv_name-portals.conf"
        if [ -e "$_rv_f" ]; then
            if head -n 1 "$_rv_f" | grep -q "^# ZORIA's portals"; then :
            elif [ "$(grep -vx 'org.freedesktop.impl.portal.FileChooser=index' "$_rv_f")" = "$_rv_old" ]; then :
            else continue; fi
        fi
        mkdir -p "$_rv_dir" && printf "# ZORIA's portals: rewritten at each login while this line is here (take it out to keep your own)\n[preferred]\ndefault=gtk\n${_rv_own}org.freedesktop.impl.portal.ScreenCast=%s\norg.freedesktop.impl.portal.Screenshot=%s\norg.freedesktop.impl.portal.Secret=gnome-keyring\n" \
            "$_rv_cast" "$_rv_cast" > "$_rv_f.tmp" && mv -f "$_rv_f.tmp" "$_rv_f"
    done
    return 0
}

# xdg-desktop-portal-wlr runs a program to have a screen chosen: ZORIA's window (tools/apps/portal.cpp) instead of a bare
# crosshair. A settings file of your own, for every desktop or for this one, is never replaced nor hidden by ours.
zoria_screen_question() {
    _rv_w="$ZORIA_BASE_CONFIG_HOME/xdg-desktop-portal-wlr"
    _rv_spelled=$_rv_names                                     # read by $XDG_CURRENT_DESKTOP, letter for letter: "wayfire"
    case " $_rv_names " in *" wayfire "*) _rv_spelled="$_rv_names Wayfire" ;; esac       # here, "Wayfire" as Wayfire says it
    [ ! -e "$_rv_w/config" ] || return 0
    for _rv_n in $_rv_spelled; do
        [ ! -e "$_rv_w/$_rv_n" ] || head -n 1 "$_rv_w/$_rv_n" | grep -q "^# ZORIA's question" || return 0
    done
    mkdir -p "$_rv_w" || return 0
    for _rv_n in $_rv_spelled; do
        printf "# ZORIA's question: rewritten at each login while this line is here (take it out to keep your own)\n[screencast]\nchooser_type=simple\nchooser_cmd=%s screen\n" \
            "${ZORIA_PORTAL_PROGRAM:-/usr/lib/zoria/zoria-portal}" > "$_rv_w/$_rv_n.tmp" && mv -f "$_rv_w/$_rv_n.tmp" "$_rv_w/$_rv_n"
    done
    return 0
}

# The user-wide systemd and D-Bus activation environment: what portals, the keyring's prompt and D-Bus-started
# applications see. Only the names given, and only those set (an unset one makes the whole call fail); appearance stays
# session-local, never XDG_CONFIG_HOME or the Qt theme. Then the portal and its backends are restarted if they run
# already: after a quick logout from KDE the same systemd --user lives on, and its portal would keep KDE's backends and
# its backends KDE's display. Usage: zoria_publish NAME...
zoria_publish() {
    [ -z "${ZORIA_TEST:-}" ] || { echo "zoria_publish: inside a test; refusing" >&2; return 1; }
    _rv_vars=""
    for _rv_v in "$@"; do
        eval "[ -n \"\${$_rv_v:-}\" ]" && _rv_vars="$_rv_vars $_rv_v"
    done
    if ! zoria_systemd; then                                    # the bus starts the portals itself, with this environment
        # shellcheck disable=SC2086
        dbus-update-activation-environment $_rv_vars >/dev/null 2>&1 || true
        dbus-send --session --type=method_call --dest=org.freedesktop.DBus /org/freedesktop/DBus org.freedesktop.DBus.StartServiceByName \
            string:org.freedesktop.impl.portal.desktop.zoria uint32:0 >/dev/null 2>&1 || true
        return 0
    fi
    # shellcheck disable=SC2086
    dbus-update-activation-environment --systemd $_rv_vars >/dev/null 2>&1 || true
    systemctl --user try-restart xdg-desktop-portal-gtk.service xdg-desktop-portal-wlr.service xdg-desktop-portal-zoria.service >/dev/null 2>&1 || true
    systemctl --user try-restart xdg-desktop-portal.service >/dev/null 2>&1 || true
    # from the start, not from the first dialog: it also answers org.freedesktop.ScreenSaver, which starts nothing itself
    systemctl --user start --no-block xdg-desktop-portal-zoria.service >/dev/null 2>&1 || true
    return 0
}
