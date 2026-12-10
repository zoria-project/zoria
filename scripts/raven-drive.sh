#!/bin/sh
# raven-drive.sh — RAVEN as a place in INDEX, the file manager (ROADMAP 27, 40): the computers RAVEN sees on your network
# show in its sidebar like drives, and files dropped on one are sent to it. RAVEN itself runs in the shell
# (services/Raven.qml); this script only asks it. Nothing is sent that you did not drop there, and a computer you have
# not met before still waits for the six digits in RAVEN's panel.
#
#   raven-drive.sh state                 one JSON line: {on, running, me, peers, transfers, dir, error}; {} when the
#                                        shell does not answer
#   raven-drive.sh send PEER PATH...     send these files and folders to that computer (its id or its name); a folder goes whole
set -u
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
ipc() { qs -p "$root" ipc call raven "$@" 2>/dev/null; }
case "${1:-}" in
    state)
        out=$(ipc state) && [ -n "$out" ] && printf '%s\n' "$out" || echo '{}' ;;
    send)
        [ $# -ge 3 ] || { echo "usage: raven-drive.sh send PEER PATH..." >&2; exit 2; }
        peer=$2; shift 2
        sent=0
        for f in "$@"; do
            p=$(realpath -- "$f" 2>/dev/null) || continue
            { [ -f "$p" ] || { [ -d "$p" ] && [ ! -L "$f" ]; }; } || { echo "skipped $f: not a file or a folder"; continue; }
            # "add" collects a file for the next sendTo without opening RAVEN's panel (one call a file: qs ipc splits an
            # argument at commas, so a name with a comma in it goes alone, through "offer", which takes it whole)
            case $p in
                *,*) [ "$sent" -gt 0 ] && { ipc sendTo "$peer" >/dev/null; sent=0; }
                     ipc offer "$p" >/dev/null && ipc sendTo "$peer" >/dev/null || { echo "error: the shell does not answer"; exit 1; }
                     total=$((${total:-0} + 1)) ;;
                *) ipc add "$p" >/dev/null || { echo "error: the shell does not answer"; exit 1; }
                   sent=$((sent + 1)); total=$((${total:-0} + 1)) ;;
            esac
        done
        [ "$sent" -gt 0 ] && { ipc sendTo "$peer" >/dev/null || { echo "error: the shell does not answer"; exit 1; }; }
        sent=${total:-0}
        echo "ok sent $sent to $peer" ;;
    *) echo "usage: raven-drive.sh state | send PEER PATH..." >&2; exit 2 ;;
esac
