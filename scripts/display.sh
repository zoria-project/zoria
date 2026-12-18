#!/bin/sh
# display.sh — screen brightness and KWin Night Color.
#
#   display.sh brightness            -> "<current> <max>"
#   display.sh set-brightness <pct>
#   display.sh night                 -> "true" | "false"
#   display.sh night-on <kelvin> | night-off
#
# Brightness backends: brightnessctl (uses logind, no root) -> KDE ScreenBrightness
# (Plasma 6.2+) -> legacy PowerDevil BrightnessControl.
# Night light outside KWin is gammastep on wlr-gamma-control (labwc, Hyprland and Wayfire all have it).
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_COMPOSITOR:-}${ZORIA_TEST:-}" ] || { ZORIA_COMPOSITOR=${REVISH_COMPOSITOR:-${ZAIAC_COMPOSITOR:-}}; [ -n "$ZORIA_COMPOSITOR" ] || unset ZORIA_COMPOSITOR; }
case "${ZORIA_COMPOSITOR:-}" in labwc|hyprland|wayfire)
    case "$1" in
        night|night-on|night-off) exec "$(dirname "$0")/../bin/zoria-helper" labwc night "$@" ;;
    esac ;;
esac
SB_DEST=org.kde.ScreenBrightness
SB_PATH=/org/kde/ScreenBrightness/display0
PD_DEST=org.kde.Solid.PowerManagement
PD_PATH=/org/kde/Solid/PowerManagement/Actions/BrightnessControl
PD_IF=org.kde.Solid.PowerManagement.Actions.BrightnessControl

prop() { dbus-send --session --print-reply --dest=$SB_DEST $SB_PATH org.freedesktop.DBus.Properties.Get string:org.kde.ScreenBrightness.Display string:"$1" 2>/dev/null | awk '/int32|uint32/{print $NF}'; }
pd() { dbus-send --session --print-reply --dest=$PD_DEST $PD_PATH $PD_IF."$1" 2>/dev/null | awk '/int32/{print $2}'; }

case "$1" in
brightness)
    if command -v brightnessctl >/dev/null 2>&1; then echo "$(brightnessctl g) $(brightnessctl m)"; exit; fi
    cur=$(prop Brightness); max=$(prop MaxBrightness)
    [ -n "$cur" ] && [ -n "$max" ] && { echo "$cur $max"; exit; }
    cur=$(pd brightness); max=$(pd brightnessMax)
    [ -n "$cur" ] && [ -n "$max" ] && { echo "$cur $max"; exit; }
    echo "0 0" ;;
set-brightness)
    pct=$2
    if command -v brightnessctl >/dev/null 2>&1; then brightnessctl -q s "${pct}%"; exit; fi
    max=$(prop MaxBrightness)
    if [ -n "$max" ]; then
        dbus-send --session --type=method_call --dest=$SB_DEST $SB_PATH org.kde.ScreenBrightness.Display.SetBrightness int32:$((max * pct / 100)) uint32:0
        exit
    fi
    max=$(pd brightnessMax)
    [ -n "$max" ] && dbus-send --session --type=method_call --dest=$PD_DEST $PD_PATH $PD_IF.setBrightness int32:$((max * pct / 100)) ;;
night)
    kreadconfig6 --file kwinrc --group NightColor --key Active --default false ;;
night-on)
    kwriteconfig6 --notify --file kwinrc --group NightColor --key Active true
    kwriteconfig6 --notify --file kwinrc --group NightColor --key Mode Constant
    kwriteconfig6 --notify --file kwinrc --group NightColor --key NightTemperature "${2:-4000}"
    dbus-send --session --type=method_call --dest=org.kde.KWin /KWin org.kde.KWin.reconfigure ;;
night-off)
    kwriteconfig6 --notify --file kwinrc --group NightColor --key Active false
    dbus-send --session --type=method_call --dest=org.kde.KWin /KWin org.kde.KWin.reconfigure ;;
esac
