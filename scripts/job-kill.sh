#!/bin/sh
# Stop one launcher job and every process it spawned. Jobs are launched through
# setsid, therefore their process id is also their process-group id.
pid=${1:-}
case "$pid" in
    ''|*[!0-9]*) exit 2 ;;
esac
[ "$pid" -gt 1 ] || exit 2          # -0 is the caller's own group, -1 everything you run

# Behave like terminal Ctrl+C first, then escalate so a stubborn child cannot
# leave the launcher displaying a permanently running job.
/usr/bin/kill -INT -- "-$pid" 2>/dev/null || exit 0
sleep 0.35
/usr/bin/kill -0 -- "-$pid" 2>/dev/null || exit 0
/usr/bin/kill -TERM -- "-$pid" 2>/dev/null || exit 0
sleep 0.65
/usr/bin/kill -0 -- "-$pid" 2>/dev/null || exit 0
/usr/bin/kill -KILL -- "-$pid" 2>/dev/null || true
