#!/bin/sh
# index-remind.sh — "Remind Me of This" in INDEX, the file manager (ROADMAP 40, 76): a file or a folder becomes a task
# on STRATA's checklist, with a reminder when a time is given. The shell keeps the checklist (services/Duties.qml);
# this only asks it. With no shell running nothing is added, and that is said.
#
#   index-remind.sh PATH [WHEN]
#       WHEN: nothing (today, no reminder) | HH:MM | +N (minutes from now) | tomorrow | tomorrow HH:MM
set -u
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
[ $# -ge 1 ] && [ -e "$1" ] || { echo "usage: index-remind.sh PATH [WHEN]" >&2; exit 2; }
path=$(realpath -- "$1" 2>/dev/null) || path=$1
shift
when=$(printf '%s' "$*" | tr 'A-Z' 'a-z' | sed 's/^ *//; s/ *$//')
ipc() { qs -p "$root" ipc call action "$@" 2>/dev/null; }

day=$(date +%F)
case $when in
    tomorrow*) day=$(date -d tomorrow +%F); when=$(printf '%s' "${when#tomorrow}" | sed 's/^ *//') ;;
    today*) when=$(printf '%s' "${when#today}" | sed 's/^ *//') ;;
esac
case $when in
    ""|+[0-9]|+[0-9][0-9]|+[0-9][0-9][0-9]|+[0-9][0-9][0-9][0-9]) ;;
    [0-9]:[0-5][0-9]|[01][0-9]:[0-5][0-9]|2[0-3]:[0-5][0-9]) ;;
    *) echo "error: when? 14:30, +30 (minutes from now), tomorrow, tomorrow 9:00, or nothing"; exit 2 ;;
esac

# qs ipc splits an argument at commas, so the task's words carry none
name=$(basename -- "$path" | tr ',' ' ')
id=$(ipc taskAdd "Look at $name" "$day") || { echo "error: the shell does not answer, nothing was added"; exit 1; }
id=$(printf '%s' "$id" | tr -d '"')
[ -n "$id" ] || { echo "error: the shell did not take the task"; exit 1; }
if [ -n "$when" ]; then
    ipc dutyAt "$id" "$when" >/dev/null || true
fi
# the file the task is about, for a shell that knows how to open it from the checklist (asked; ignored where it is not known)
case $path in *,*) ;; *) ipc dutyFile "$id" "$path" >/dev/null 2>&1 || true ;; esac
if [ -n "$when" ]; then echo "On STRATA's checklist: Look at $name ($when)"; else echo "On STRATA's checklist: Look at $name"; fi
