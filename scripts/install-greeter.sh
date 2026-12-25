#!/bin/sh
# install-greeter.sh — the ZORIA greeter for greetd (greeter/): a Quickshell login screen in a labwc of its own.
#
#   install-greeter.sh [PRESET]    stage it in the colours of PRESET (default: the active one) and print the commands that
#                                  install it; they need root, so you run them. It never uses sudo itself.
#
# The greeter runs as greetd's `greeter` user, which cannot read your home: a checkout's greeter is copied to
# /usr/local/share/zoria-greeter (the zoria package has it in /usr/share/zoria/greeter). Its look file,
# /etc/zoria/greeter.conf, is handed to your user, so a preset change recolours the login screen by itself.
set -u
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cfg="${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
preset="${1:-$(cat "$cfg/zoria/preset" 2>/dev/null || echo standard)}"
command -v greetd >/dev/null 2>&1 || echo "note: greetd is not installed (sudo pacman -S --needed greetd)"
command -v labwc >/dev/null 2>&1 || echo "note: labwc is not installed; the greeter runs in it (sudo pacman -S --needed labwc)"
stage="${XDG_CACHE_HOME:-$HOME/.cache}/zoria/greeter"
rm -rf "$stage" && mkdir -p "$stage/etc"
helper="$root/bin/zoria-helper"
[ -x "$helper" ] || sh "$root/scripts/build-helper.sh" >/dev/null
"$helper" adapter sddm "$preset" > "$stage/etc/greeter.conf" || { echo "no login look for preset '$preset'"; exit 1; }
picture=$("$helper" adapter sddm wallpaper "$preset")
if [ -n "$picture" ]; then
    cp "$picture" "$stage/etc/greeter-background.png"
    sed -i "s|^background=.*|background=/etc/zoria/greeter-background.png|" "$stage/etc/greeter.conf"
else
    : > "$stage/etc/greeter-background.png"
fi
case "$root" in
    /usr/share/zoria) start=/usr/share/zoria/greeter/start.sh; copy="" ;;
    *) start=/usr/local/share/zoria-greeter/start.sh
       copy="sudo rm -rf /usr/local/share/zoria-greeter && sudo cp -r '$root/greeter' /usr/local/share/zoria-greeter" ;;
esac
printf '[terminal]\nvt = 1\n\n[default_session]\ncommand = "%s"\nuser = "greeter"\n' "$start" > "$stage/config.toml"
user=$(id -un)
echo "Staged the ZORIA greeter for preset '$preset' in:"
echo "  $stage"
echo
echo "Install it (these need root; run them yourself):"
[ -n "$copy" ] && echo "  $copy"
echo "  sudo install -d /etc/zoria && sudo install -m644 -o $user '$stage/etc/greeter.conf' '$stage/etc/greeter-background.png' /etc/zoria/"
echo "  sudo install -d -o greeter -g greeter /var/lib/zoria-greeter"
echo "  sudo cp /etc/greetd/config.toml /etc/greetd/config.toml.before-zoria 2>/dev/null; sudo install -m644 '$stage/config.toml' /etc/greetd/config.toml"
echo
echo "Then switch the login manager (from the next boot; save your work first):"
if [ -d /run/systemd/system ]; then echo "  sudo systemctl disable sddm.service; sudo systemctl enable greetd.service"
else echo "  sudo rc-update del display-manager default; sudo rc-update add greetd default"; fi
echo
echo "Back to SDDM:"
if [ -d /run/systemd/system ]; then echo "  sudo systemctl disable greetd.service; sudo systemctl enable sddm.service"
else echo "  sudo rc-update del greetd default; sudo rc-update add display-manager default"; fi
