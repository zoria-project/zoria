#!/bin/sh
# nox-send.sh — send files or folders to NOX, the local agent (services/Nox.qml), from outside the shell: the file
# manager's actions (integrations/nemo/revish-nox*.nemo_action). They wait in the NOX panel, which opens, until your next
# message there carries them; --summarise and --rename ask at once (a rename is only suggested, and the file is renamed by
# a command that waits for your click). Nothing is sent anywhere else.
#
#   nox-send.sh [--summarise | --rename] PATH...
set -u
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
verb=
case "${1:-}" in
    --summarise) verb=summarise; shift ;;
    --rename) verb=rename; shift ;;
esac
[ $# -gt 0 ] || { echo "usage: nox-send.sh [--summarise | --rename] PATH..." >&2; exit 2; }
for f in "$@"; do
    p=$(realpath -- "$f") || continue
    if [ -d "$p" ]; then dir=true; call=attachDir; else dir=false; call=attachFile; fi
    if [ -n "$verb" ]; then
        qs -p "$root" ipc call nox verb "$verb" "$p" "$dir" >/dev/null 2>&1
    else
        qs -p "$root" ipc call nox "$call" "$p" >/dev/null 2>&1
    fi || { echo "nox-send.sh: the shell does not answer" >&2; exit 1; }
done
