#!/bin/sh
# Return control to the display manager. Never stop a user-wide target or
# select a session by user name (there may be another login on another seat).
set -u
fail() {
    echo "ZORIA: $1" >&2
    notify-send -a ZORIA "Log out failed" "$1" 2>/dev/null || :
    exit 1
}
case "${1:-}" in
    labwc)
        labwc --exit || fail "Could not ask labwc to exit."
        ;;
    hyprland)
        sh "$(dirname -- "$0")/hypr-dispatch.sh" 'hl.dsp.exit()' exit || fail "Hyprland refused to exit."
        ;;
    wayfire)
        # A nested test compositor can inherit the host's logind session.
        [ -z "${REVISH_TEST:-}" ] || exit 1
        [ "${REVISH_REAL_SESSION:-}" = 1 ] || fail "Wayfire was started outside the login session."
        sid=$(loginctl show-session self --property=Id --value) || fail "Cannot identify this login session."
        case "$sid" in ''|*[!a-zA-Z0-9]*) fail "Invalid login session identifier." ;; esac
        [ -z "${XDG_SESSION_ID:-}" ] || [ "$sid" = "$XDG_SESSION_ID" ] || fail "The login session changed."
        # Do not terminate the session scope. It includes sddm-helper.
        helper="$(dirname -- "$0")/../bin/revish-helper"
        "$helper" wf logout "$sid" || fail "Could not identify or stop Wayfire for this login."
        ;;
    *) exit 2 ;;
esac
