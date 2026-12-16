#!/bin/sh
# hypr-dispatch.sh — send a Hyprland dispatcher in whichever form this Hyprland takes. The one place that decides.
#
# A hyprland.lua session (the stock one on 0.56) takes dispatchers as Lua expressions and refuses the classic names; a
# hyprland.conf session is the other way round. Whichever form is right answers "ok" (a refusal prints an error).
#
#   hypr-dispatch.sh 'hl.dsp.focus({ workspace = 3 })' workspace 3     Lua form first, then the classic one
#   hypr-dispatch.sh --is-lua                                           exit 0 when Hyprland takes the Lua form
if [ "${1:-}" = "--is-lua" ]; then
    hyprctl dispatch 'hl.dsp.no_op()' 2>/dev/null | grep -qx ok
    exit $?
fi
[ $# -ge 2 ] || { echo "usage: hypr-dispatch.sh LUA_EXPRESSION CLASSIC_DISPATCHER [ARGUMENT...]" >&2; exit 2; }
lua=$1; shift
hyprctl dispatch "$lua" 2>/dev/null | grep -qx ok && exit 0
hyprctl dispatch "$@" 2>/dev/null | grep -qx ok
