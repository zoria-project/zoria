#!/bin/sh
# install-plugins.sh — the optional compositor plugins of ReviSH (PRESETS A.5, Appendix B #5): title bars and double borders on
# Hyprland, and the stock Wayfire plugins the presets use. Without them every preset still works with a plain frame.
#
#   install-plugins.sh            report what is installed and what would be done (changes nothing)
#   install-plugins.sh --yes      install the Hyprland plugins with hyprpm (clones and builds hyprland-plugins from GitHub, as you)
#
# It never uses sudo and never installs system packages: where one is missing it prints the command for you to run.
set -u
yes=0; [ "${1:-}" = "--yes" ] && yes=1
have() { command -v "$1" >/dev/null 2>&1; }
row() { printf '%-34s %s\n' "$1" "$2"; }

echo "== Hyprland (title bars: hyprbars, double borders: borders-plus-plus)"
if ! have Hyprland; then row "Hyprland" "not installed"; else row "Hyprland" "$(Hyprland --version 2>/dev/null | head -1)"; fi
if have hyprpm; then
    row "hyprpm" "present"
    if [ "$yes" = 1 ]; then
        hyprpm update || { echo "hyprpm update failed (it needs the Hyprland headers, cmake, meson, cpio, pkg-config and git)"; exit 1; }
        hyprpm add https://github.com/hyprwm/hyprland-plugins || true
        hyprpm enable hyprbars
        hyprpm enable borders-plus-plus
        hyprpm reload -n || true
        echo "done: the generated Hyprland file loads them at start with 'hyprpm reload -n'"
    else
        hyprpm list 2>/dev/null | sed 's/^/   /'
        echo "   run with --yes to add hyprland-plugins and enable hyprbars and borders-plus-plus"
    fi
else
    row "hyprpm" "not installed"
    built="${REVISH_HYPR_PLUGINS:-${XDG_DATA_HOME:-$HOME/.local/share}/revish/hyprland-plugins}"
    if [ -f "$built/hyprbars.so" ]; then
        row "built without hyprpm" "$built ($(ls "$built" | grep -c '\.so$') plugins)"
    elif [ "$yes" = 1 ]; then
        echo "   building them without hyprpm (needs no root):"
        sh "$(dirname "$0")/build-hyprland-plugins.sh"
    else
        echo "   run with --yes, or: sh $(dirname "$0")/build-hyprland-plugins.sh   (builds hyprbars and borders-plus-plus as your user)"
    fi
    echo "   hyprpm ships with the Hyprland package on most distributions; here it is missing. Install it (and the matching headers)"
    echo "   with your package manager, then run this script again with --yes. Until then the title bar is the shell's window strip"
    echo "   and double borders are drawn as one border."
fi

echo
echo "== Wayfire (stock plugins; the frame is one colour without the optional revish-deco plugin)"
dir=""; for d in /usr/lib64/wayfire /usr/lib/wayfire; do [ -d "$d" ] && dir="$d"; done
if [ -n "$dir" ]; then
    for p in decoration blur animate vswitch window-rules winshadows simple-tile ipc ipc-rules wsets; do
        if [ -e "$dir/lib$p.so" ]; then row "$p" "present"; else row "$p" "missing"; fi
    done
else
    row "wayfire plugins" "directory not found"
fi
echo "   rounded corners (rounded-corners / wayfire-shadows) are third-party plugins; install them from your distribution's repository"
echo "   when you want radius on Wayfire, otherwise frames stay square."
