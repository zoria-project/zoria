#!/bin/sh
# raven-send.sh PATH... — "Send with RAVEN…" from the file manager (ROADMAP 27; services/Raven.qml): the files wait in
# RAVEN's panel, which opens, until you pick the computer they go to. Nothing is sent by this script itself.
set -u
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
[ $# -gt 0 ] || { echo "usage: raven-send.sh PATH..." >&2; exit 2; }
for f in "$@"; do
    p=$(realpath -- "$f") || continue
    [ -f "$p" ] || continue
    qs -p "$root" ipc call raven offer "$p" >/dev/null 2>&1 || { echo "raven-send.sh: the shell does not answer" >&2; exit 1; }
done
