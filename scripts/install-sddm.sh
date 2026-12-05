#!/bin/sh
# install-sddm.sh — the ReviSH login screen for SDDM.
#
#   install-sddm.sh [PRESET]     stage the theme in the colours of PRESET (default: the active one) and print the commands
#                                that install it; they need root, so you run them
#
# After that one installation a preset change recolours the login screen by itself: the two files that hold the colours
# and the picture are given to your user. The QML of the theme stays root's. It never uses sudo itself.
set -u
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cfg="${REVISH_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
preset="${1:-$(cat "$cfg/revish/preset" 2>/dev/null || echo standard)}"
command -v sddm >/dev/null 2>&1 || { echo "SDDM is not installed; nothing to do."; exit 1; }
stage="${XDG_CACHE_HOME:-$HOME/.cache}/revish/sddm/revish"
mkdir -p "$(dirname "$stage")"
helper="$root/bin/revish-helper"
[ -x "$helper" ] || sh "$root/scripts/build-helper.sh" >/dev/null
"$helper" adapter sddm stage "$preset" "$stage" >/dev/null || { echo "no login look for preset '$preset'"; exit 1; }
user=$(id -un)
echo "Staged the ReviSH login screen for preset '$preset' in:"
echo "  $stage"
echo
echo "Install it (these need root; run them yourself):"
echo "  sudo rm -rf /usr/share/sddm/themes/revish && sudo cp -r '$stage' /usr/share/sddm/themes/revish"
echo "  sudo chown $user /usr/share/sddm/themes/revish/theme.conf.user /usr/share/sddm/themes/revish/background.png"
echo "  printf '[Theme]\\nCurrent=revish\\n' | sudo tee /etc/sddm.conf.d/zz-revish.conf >/dev/null"
echo
echo "Look at it without logging out:"
echo "  sddm-greeter-qt6 --test-mode --theme '$stage'"
echo
echo "Back to your previous login screen:"
echo "  sudo rm /etc/sddm.conf.d/zz-revish.conf"
