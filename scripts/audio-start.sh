#!/bin/sh
# audio-start.sh [again] — PipeWire where systemd does not start it: OpenRC's own user services when they are there,
# Gentoo's launcher, else the three programs themselves. Nothing when it runs already; `again` starts it anew.
# The session calls it (scripts/session-common.sh), and the launcher's `pipewire`.
set -u
have() { command -v "$1" >/dev/null 2>&1; }
have pipewire || exit 0
rcs=rc-service; have rc-service || rcs=/sbin/rc-service          # a user's PATH may leave /sbin out
me=$(id -u)
runs() { pgrep -u "$me" -x "$1" >/dev/null 2>&1; }
services=""
if have "$rcs"; then for s in pipewire pipewire-pulse wireplumber; do "$rcs" --user --exists "$s" >/dev/null 2>&1 && services="$services $s"; done; fi
if [ "${1:-}" = again ]; then
    if [ -n "$services" ]; then for s in $services; do "$rcs" --user "$s" restart || exit; done; exit 0; fi
    have gentoo-pipewire-launcher && { setsid -f gentoo-pipewire-launcher restart >/dev/null 2>&1; exit; }
    for s in wireplumber pipewire-pulse pipewire; do pkill -u "$me" -x "$s"; done
    sleep 0.5
elif runs pipewire; then exit 0
fi
if [ -n "$services" ]; then for s in $services; do "$rcs" --user "$s" start; done; exit 0; fi
have gentoo-pipewire-launcher && { setsid -f gentoo-pipewire-launcher >/dev/null 2>&1; exit; }
setsid -f pipewire >/dev/null 2>&1
n=0; while [ $n -lt 30 ] && [ ! -S "${XDG_RUNTIME_DIR:-/run/user/$me}/pipewire-0" ]; do n=$((n+1)); sleep 0.1; done
for s in wireplumber pipewire-pulse; do runs "$s" || { have "$s" && setsid -f "$s" >/dev/null 2>&1; }; done
exit 0
