#!/bin/sh
# screen-power.sh off|on — turn every screen off (dark, still configured) or on again: swayidle calls it after the
# inactivity the settings give (Settings → Power, revish-helper idle) and again at the first key or mouse move.
# wlopm drives the output power protocol that Hyprland, Wayfire and labwc all speak (optional package); without it
# Hyprland's own dpms dispatcher is asked, in whichever form this Hyprland takes (scripts/hypr-dispatch.sh).
case "${1:-}" in off|on) ;; *) echo "usage: screen-power.sh off|on" >&2; exit 2 ;; esac
if command -v wlopm >/dev/null 2>&1; then
    exec wlopm "--$1" '*'
fi
if [ -n "${HYPRLAND_INSTANCE_SIGNATURE:-}" ] && command -v hyprctl >/dev/null 2>&1; then
    exec sh "$(dirname "$0")/hypr-dispatch.sh" "hl.dsp.dpms({ action = \"$1\" })" dpms "$1"
fi
echo "screen-power.sh: no way to turn the screens $1 here (install wlopm)" >&2
exit 1
