#!/bin/sh
# admin-term.sh — the two real shells of the admin panel.
#
#   log   the panel runs every GUI action here, visibly (sudo prompts, pacman, journalctl -f …)
#   user  your own shell for anything the GUI does not cover
#
# Both are tmux sessions on a private tmux server (socket "revish-admin", your own tmux and
# its config are never touched) running your login shell ($SHELL, e.g. fish). One alacritty
# window ("tty") shows the session picked by the LOG / SHELL tabs; switching tabs just
# switches its tmux client. Wayland cannot embed another app's window into a layer-shell
# surface, so the panel leaves a click-through hole and this script parks the borderless
# window under it. Closing the panel closes the window; the sessions keep running until
# you leave them with Esc/exit.
#
# POSIX sh on purpose — it does not depend on your interactive shell.
#
#   admin-term.sh probe
#   admin-term.sh place NAME X Y W H FOCUS SESSION   start if needed (showing SESSION), place, raise
#   admin-term.sh switch SESSION             show another session in the window
#   admin-term.sh move  NAME X Y W H         geometry only (while dragging a splitter)
#   admin-term.sh hide  NAME                 close the window (session stays)
#   admin-term.sh focus NAME
#   admin-term.sh send  NAME CMD             type CMD + Enter (creates the session if needed)
#   admin-term.sh wait  NAME                 block until NAME is back at its shell prompt
#   admin-term.sh idle-exit                  "exit" every session sitting at a prompt
#   admin-term.sh escape NAME                Esc pressed inside a shell (tmux key binding)
SOCK=revish-admin
VERSION=v4
SELF=$(readlink -f "$0" 2>/dev/null || echo "$0")
USER_SHELL=${SHELL:-/bin/sh}
SHELLS_RE='^(fish|bash|zsh|sh|dash|ksh|mksh|nu|elvish|xonsh)$'

t() { tmux -L "$SOCK" "$@"; }
cls() { echo "revish-admin-$1"; }
find_win() { kdotool search --class "^$(cls "$1")\$" 2>/dev/null | head -n 1; }

at_prompt() {
    cur=$(t display-message -p -t "$1" '#{pane_current_command}' 2>/dev/null) || return 1
    printf '%s\n' "$cur" | grep -Eq "$SHELLS_RE"
}

server_setup() {
    # server-wide options of the private server only
    t set -g status off
    t set -g escape-time 10
    t set -g mouse on
    t set -g history-limit 50000
    t set -g default-terminal tmux-256color
    t set -g set-clipboard on
    t set -g focus-events on
    t set -g detach-on-destroy off
    t set -g default-shell "$USER_SHELL"
    t set -g pane-border-style "fg=#2e3136"
    t set -g message-style "bg=#e8ecf0,fg=#0c0d0f"
    t set -g mode-style "bg=#e8ecf0,fg=#0c0d0f"
    t set -ga terminal-overrides ",alacritty:RGB"
    # Esc at a shell prompt closes the panel and leaves that shell; inside vim/htop/sudo it is a normal Esc
    t bind -n Escape if -F "#{m/r:$SHELLS_RE,#{pane_current_command}}" \
        "run-shell -b 'sh \"$SELF\" escape #{session_name}'" "send-keys Escape"
    # Shift+Esc: always a plain Esc
    t bind -n S-Escape send-keys Escape
}

ensure_session() {
    t has-session -t "$1" 2>/dev/null && return 0
    t -f /dev/null new-session -d -s "$1" -c "$HOME" "$USER_SHELL" || return 1
    server_setup
}

cleanup_legacy() {
    # v1/v2: window "revish-admin-term" + a session on the default tmux server; v3: one window per shell
    for old in $(kdotool search --class '^revish-admin-(term|log|user)$' 2>/dev/null); do
        kdotool windowclose "$old" >/dev/null 2>&1
    done
    tmux has-session -t revish-admin 2>/dev/null && tmux kill-session -t revish-admin 2>/dev/null
    return 0
}

close_win() {
    id=$(find_win "$1")
    [ -z "$id" ] && return 0
    kdotool windowclose "$id" >/dev/null 2>&1
    sleep 0.25
    [ -n "$(find_win "$1")" ] && pkill -f -- "--class $(cls "$1")" 2>/dev/null
    return 0
}

geometry() { # NAME ID X Y W H
    kdotool windowstate --remove minimized --add above --add skip_taskbar --add skip_pager --add no_border "$2" \
        windowmove "$2" "$3" "$4" windowsize "$2" "$5" "$6" >/dev/null 2>&1
}

case "$1" in
probe)
    for x in alacritty kdotool tmux; do command -v "$x" >/dev/null 2>&1 && echo "$x"; done
    ;;
place)
    name=$2; x=$3; y=$4; w=$5; h=$6; foc=${7:-0}; session=${8:-user}
    cleanup_legacy
    ensure_session "$session" || { echo "NOSESSION"; exit 1; }
    id=$(find_win "$name")
    # windows from an older version of this script: replace
    if [ -n "$id" ] && [ "$(kdotool getwindowname "$id" 2>/dev/null)" != "revish-admin $name $VERSION" ]; then
        close_win "$name"; id=""
    fi
    if [ -z "$id" ]; then
        setsid -f alacritty --class "$(cls "$name"),$(cls "$name")" --title "revish-admin $name $VERSION" \
            -o 'window.decorations="None"' -o 'window.dynamic_title=false' \
            -o 'window.startup_mode="Windowed"' -o 'window.padding={x=6,y=4}' \
            -e tmux -L "$SOCK" attach-session -t "$session" >/dev/null 2>&1
        i=0
        while [ $i -lt 40 ]; do
            sleep 0.1
            id=$(find_win "$name")
            [ -n "$id" ] && break
            i=$((i + 1))
        done
        [ -z "$id" ] && { echo "NOWINDOW"; exit 1; }
    fi
    sh "$SELF" switch "$session"
    geometry "$name" "$id" "$x" "$y" "$w" "$h"
    [ "$foc" = 1 ] && kdotool windowactivate "$id" >/dev/null 2>&1
    sleep 0.25   # KWin may still run its own placement for a fresh window
    geometry "$name" "$id" "$x" "$y" "$w" "$h"
    [ "$foc" = 1 ] && kdotool windowactivate "$id" >/dev/null 2>&1
    echo "PLACED $id"
    ;;
switch)
    ensure_session "$2" || exit 1
    for c in $(t list-clients -F '#{client_name}' 2>/dev/null); do
        t switch-client -c "$c" -t "$2" 2>/dev/null
    done
    ;;
move)
    id=$(find_win "$2")
    [ -n "$id" ] && kdotool windowmove "$id" "$3" "$4" windowsize "$id" "$5" "$6" >/dev/null 2>&1
    ;;
hide)
    close_win "$2"
    ;;
focus)
    id=$(find_win "$2")
    [ -n "$id" ] && kdotool windowactivate "$id" >/dev/null 2>&1
    ;;
send)
    name=$2; shift 2
    ensure_session "$name" || { echo "NOSESSION"; exit 1; }
    # clear whatever is half-typed on the prompt, then type the command
    at_prompt "$name" && t send-keys -t "$name" C-u
    t send-keys -t "$name" -l -- "$*"
    t send-keys -t "$name" Enter
    echo "SENT"
    ;;
wait)
    # give the command a moment to start, then wait for the prompt to come back
    sleep 0.6
    n=0
    while ! at_prompt "$2"; do
        t has-session -t "$2" 2>/dev/null || break
        sleep 0.4
        n=$((n + 1))
        [ $n -gt 9000 ] && break   # 1 h
    done
    echo "DONE"
    ;;
idle-exit)
    for s in log user; do
        if t has-session -t "$s" 2>/dev/null && at_prompt "$s"; then
            t send-keys -t "$s" C-u
            t send-keys -t "$s" -l exit
            t send-keys -t "$s" Enter
        fi
    done
    ;;
escape)
    # close the panel first (it closes the windows), then leave the idle shells
    qs -c revish ipc call admin shellEscape >/dev/null 2>&1 || {
        for s in log user; do close_win "$s"; done
        sh "$SELF" idle-exit
    }
    ;;
esac
