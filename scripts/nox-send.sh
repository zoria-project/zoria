#!/bin/sh
# nox-send.sh — send files or folders to NOX, the local agent (services/Nox.qml), from outside the shell: the file
# manager's "Send to NOX" (integrations/nemo/revish-nox.nemo_action). They wait in the NOX panel, which opens, until
# your next message there carries them. Nothing is sent anywhere else.
#
#   nox-send.sh PATH...
set -u
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
[ $# -gt 0 ] || { echo "usage: nox-send.sh PATH..." >&2; exit 2; }
for f in "$@"; do
    p=$(realpath -- "$f") || continue
    if [ -d "$p" ]; then call=attachDir; else call=attachFile; fi
    qs -p "$root" ipc call nox "$call" "$p" >/dev/null 2>&1 || { echo "nox-send.sh: the shell does not answer" >&2; exit 1; }
done
