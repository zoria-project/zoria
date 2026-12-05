#!/bin/sh
# pacman-hook.sh — runs as root in a fresh Arch container (tests/pacman_hook_container.sh): ReviSH's pacman hook
# (integrations/pacman/revish-hyprland-plugins.hook) on a real `pacman -S hyprland`, for a user whose title-bar plugins
# were built for another Hyprland. Results in /out.
set -eu
pacman -Syu --noconfirm >/out/pacman.txt 2>&1
pacman -S --noconfirm --needed hyprland git base-devel python >>/out/pacman.txt 2>&1
useradd -m -s /usr/bin/bash tester
# the plugins, built once as the user (what scripts/build-hyprland-plugins.sh does on a real machine)
runuser -l tester -s /bin/sh -c "sh /src/scripts/build-hyprland-plugins.sh" >/out/first-build.txt 2>&1 || true
dest=/home/tester/.local/share/revish/hyprland-plugins
ls -la "$dest" >/out/first-build-files.txt 2>&1 || true
# as if they were built for the Hyprland before this one
echo 0000000000000000000000000000000000000000 > "$dest/built-for"
chown tester: "$dest/built-for"
# the hook as install.sh stages it, for this user and this checkout
mkdir -p /etc/pacman.d/hooks
sed -e "s|@USER@|tester|g" -e "s|@ROOT@|/src|g" /src/integrations/pacman/revish-hyprland-plugins.hook > /etc/pacman.d/hooks/revish-hyprland-plugins.hook
pacman -S --noconfirm hyprland >/out/update.txt 2>&1          # a reinstall is an Upgrade transaction: the hook fires
# the rebuild runs in the background: wait for it
for i in $(seq 1 120); do
    [ "$(cat "$dest/built-for")" != 0000000000000000000000000000000000000000 ] && break
    sleep 5
done
cp /home/tester/.cache/revish/hyprland-plugins-rebuild.log /out/rebuild.log 2>/dev/null || true
echo "built-for: $(cat "$dest/built-for")" > /out/result.txt
echo "hyprland: $(Hyprland --version | sed -n 's/.*at commit \([0-9a-f]\{40\}\).*/\1/p' | head -n 1)" >> /out/result.txt
ls -la "$dest" >> /out/result.txt
