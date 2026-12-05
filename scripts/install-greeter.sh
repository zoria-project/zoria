#!/bin/sh
# install-greeter.sh — the ReviSH greeter for greetd (greeter/): a Quickshell login screen in a labwc of its own.
#
#   install-greeter.sh [PRESET]    stage it in the colours of PRESET (default: the active one) and print the commands that
#                                  install it; they need root, so you run them. It never uses sudo itself.
#
# The greeter runs as greetd's `greeter` user, which cannot read your home: a checkout's greeter is copied to
# /usr/local/share/revish-greeter (the revish package has it in /usr/share/revish/greeter). Its look file,
# /etc/revish/greeter.conf, is handed to your user, so a preset change recolours the login screen by itself.
set -u
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cfg="${REVISH_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
preset="${1:-$(cat "$cfg/revish/preset" 2>/dev/null || echo standard)}"
command -v greetd >/dev/null 2>&1 || echo "note: greetd is not installed (sudo pacman -S --needed greetd)"
command -v labwc >/dev/null 2>&1 || echo "note: labwc is not installed; the greeter runs in it (sudo pacman -S --needed labwc)"
stage="${XDG_CACHE_HOME:-$HOME/.cache}/revish/greeter"
rm -rf "$stage" && mkdir -p "$stage/etc"
helper="$root/bin/revish-helper"
[ -x "$helper" ] || sh "$root/scripts/build-helper.sh" >/dev/null
"$helper" adapter sddm "$preset" > "$stage/etc/greeter.conf" || { echo "no login look for preset '$preset'"; exit 1; }
picture=$("$helper" adapter sddm wallpaper "$preset")
if [ -n "$picture" ]; then
    cp "$picture" "$stage/etc/greeter-background.png"
    sed -i "s|^background=.*|background=/etc/revish/greeter-background.png|" "$stage/etc/greeter.conf"
else
    : > "$stage/etc/greeter-background.png"
fi
case "$root" in
    /usr/share/revish) start=/usr/share/revish/greeter/start.sh; copy="" ;;
    *) start=/usr/local/share/revish-greeter/start.sh
       copy="sudo rm -rf /usr/local/share/revish-greeter && sudo cp -r '$root/greeter' /usr/local/share/revish-greeter" ;;
esac
printf '[terminal]\nvt = 1\n\n[default_session]\ncommand = "%s"\nuser = "greeter"\n' "$start" > "$stage/config.toml"
user=$(id -un)
echo "Staged the ReviSH greeter for preset '$preset' in:"
echo "  $stage"
echo
echo "Install it (these need root; run them yourself):"
[ -n "$copy" ] && echo "  $copy"
echo "  sudo install -d /etc/revish && sudo install -m644 -o $user '$stage/etc/greeter.conf' '$stage/etc/greeter-background.png' /etc/revish/"
echo "  sudo install -d -o greeter -g greeter /var/lib/revish-greeter"
echo "  sudo cp /etc/greetd/config.toml /etc/greetd/config.toml.before-revish 2>/dev/null; sudo install -m644 '$stage/config.toml' /etc/greetd/config.toml"
echo
echo "Then switch the login manager (from the next boot; save your work first):"
echo "  sudo systemctl disable sddm.service; sudo systemctl enable greetd.service"
echo
echo "Back to SDDM:"
echo "  sudo systemctl disable greetd.service; sudo systemctl enable sddm.service"
