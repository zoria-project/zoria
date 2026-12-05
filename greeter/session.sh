#!/bin/sh
# session.sh ID — what the ReviSH greeter asks greetd to start: the Exec line of the session entry ID, with the session's
# own output in ~/.local/state/revish/session.log (as SDDM keeps wayland-session.log; scripts/bug-report.sh collects it).
# greetd runs its command through `sh -c "... exec <words joined by spaces>"`, so the greeter passes only words without
# spaces or quotes: this script's path and the entry's id.
id=${1:-}
for dir in ${REVISH_GREETER_SESSIONS:-/usr/local/share/wayland-sessions /usr/share/wayland-sessions}; do
    [ -f "$dir/$id.desktop" ] && entry="$dir/$id.desktop" && break
done
log="${XDG_STATE_HOME:-$HOME/.local/state}/revish"
if mkdir -p "$log" 2>/dev/null; then
    [ -f "$log/session.log" ] && mv -f "$log/session.log" "$log/session.log.old"
    exec >"$log/session.log" 2>&1
fi
[ -n "${entry:-}" ] || { echo "revish: no session entry '$id'" >&2; exit 1; }
cmd=$(sed -n 's/^Exec=//p' "$entry" | head -n 1 | sed 's/ *%[a-zA-Z]//g')
echo "revish: $(date -Is) starting $id: $cmd"
exec /bin/sh -c "exec $cmd"
