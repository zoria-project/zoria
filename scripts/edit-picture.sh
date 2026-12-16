#!/bin/sh
# Notification pictures are local files. Keep the filename a single argument.
set -eu
fail() {
    notify-send -a ZORIA "Cannot edit picture" "$1" || :
    exit 1
}
case "${1:-}" in
    /*) ;;
    *) fail "Expected a local picture." ;;
esac
[ -f "$1" ] && [ -r "$1" ] || fail "The picture is no longer available."
for editor in swappy satty krita gimp pinta; do
    command -v "$editor" >/dev/null 2>&1 || continue
    case "$editor" in
        swappy|satty) exec "$editor" -f "$1" ;;
        *) exec "$editor" "$1" ;;
    esac
done
fail "Install Swappy, Satty, Krita, GIMP or Pinta to edit pictures."
