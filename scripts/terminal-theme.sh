#!/bin/sh
# Paint a running embedded PTY without typing a visible command into its shell.
# fd/1 is the PTY slave; OSC sequences written there are consumed by the
# terminal emulator exactly like application output.
pid=$1
bg=$2
fg=$3
critical=$4
amber=$5
accent=$6
dim=$7
raised=$8
line=$9

case "$pid" in *[!0-9]*|'') exit 0 ;; esac
[ -w "/proc/$pid/fd/1" ] || exit 0
exec 3>"/proc/$pid/fd/1" || exit 0

"$(dirname "$0")/../bin/revish-helper" terminal palette osc "$bg" "$fg" "$accent" "$critical" "$amber" >&3
