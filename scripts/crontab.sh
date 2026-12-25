#!/bin/sh
# crontab.sh — ALMANAC's lines in your crontab, where no systemd timers are (OpenRC).
#   add NAME LINES       adds LINES (ZORIA's mark and the job) at the end; refused when NAME is there already
#   remove LINE          takes that line out, once, with ZORIA's mark above it
# The crontab is written whole, from what `crontab -l` says at that moment; when it cannot be read, nothing is written.
set -u
export LC_ALL=C
command -v crontab >/dev/null 2>&1 || { echo "no cron is installed: cronie, dcron or fcron brings one"; exit 1; }
if ! now=$(crontab -l 2>&1); then
    case "$now" in *[Nn]"o crontab"*|*"o such file"*|"") now= ;; *) echo "your crontab could not be read: $now"; exit 1 ;; esac
fi
put() { [ -z "$1" ] || printf '%s\n' "$1"; }
case "${1:-}" in
    add)
        [ $# -eq 3 ] || exit 2
        put "$now" | N="# ZORIA: $2" awk '$0 == ENVIRON["N"] || index($0, ENVIRON["N"] " — ") == 1 { found = 1 } END { exit !found }' && { echo "$2 is there already"; exit 1; }
        new=$(put "$now"; printf '%s' "$3") ;;
    remove)
        [ $# -eq 2 ] || exit 2
        new=$(put "$now" | L="$2" awk '
            function keep() { if (held) print mark; held = 0 }
            !gone && $0 == ENVIRON["L"] { gone = 1; held = 0; next }
            { keep() }
            /^# ZORIA: / { mark = $0; held = 1; next }
            { print }
            END { keep(); exit !gone }') || { echo "that line is not in your crontab any more"; exit 1; } ;;
    *) echo "usage: crontab.sh add NAME LINES | remove LINE" >&2; exit 2 ;;
esac
put "$new" | crontab - || exit 1
[ "$1" = add ] && printf 'added to your crontab:\n%s\n' "$3" || echo removed
