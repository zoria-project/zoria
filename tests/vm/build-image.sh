#!/bin/sh
# build-image.sh — the system of the greeter test VM (tests/vm/run.py), configured inside a container, which the host then
# exports and turns into an ext4 disk (podman export | mkfs.ext4 -d). Runs as the container's root; nothing is mounted.
# The VM's only account is `tester` with the password `test-pass`: its own PAM, nothing of the host's.
set -eux
pacman -Syu --noconfirm >/dev/null
pacman -S --noconfirm --needed linux mkinitcpio mesa labwc greetd wlr-randr noto-fonts ttf-nerd-fonts-symbols \
    xkeyboard-config systemd-sysvcompat >/dev/null
pacman -U --noconfirm /pkg/revish.pkg.tar.zst >/dev/null
echo revish-vm > /etc/hostname
ln -sf /usr/share/zoneinfo/UTC /etc/localtime
echo LANG=C.UTF-8 > /etc/locale.conf
systemd-machine-id-setup
systemctl mask systemd-firstboot.service              # no questions at the first boot
useradd -m -s /bin/bash tester
echo "tester:test-pass" | chpasswd
passwd -l root
printf '[terminal]\nvt = 1\n\n[default_session]\ncommand = "/usr/bin/revish-greeter"\nuser = "greeter"\n' > /etc/greetd/config.toml
systemctl enable greetd.service serial-getty@ttyS0.service
install -d -o greeter -g greeter /var/lib/revish-greeter
runuser -u tester -- env HOME=/home/tester revish-setup --labwc > /root/setup.txt 2>&1 || true
kver=$(ls /usr/lib/modules | head -n 1)
mkinitcpio -k "$kver" -g /boot/initramfs-test.img -S autodetect >/dev/null 2>&1
cp /boot/initramfs-test.img /usr/lib/modules/"$kver"/vmlinuz /vm/
mv /vm/initramfs-test.img /vm/initramfs.img
cp /root/setup.txt /vm/setup.txt
