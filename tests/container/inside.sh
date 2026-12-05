#!/bin/sh
# inside.sh — runs as root in a fresh Arch container (tests/package_container.sh): installs the revish package the way a
# user would (pacman pulls what it depends on), makes a new user, and hands over to as-tester.sh. Results go to /out.
set -eu
pacman -Syu --noconfirm >/out/pacman.txt 2>&1
pacman -U --noconfirm /pkg/revish.pkg.tar.zst >>/out/pacman.txt 2>&1
pacman -Ql revish > /out/files.txt
# what a labwc user has besides; the test drives it with wtype and grim, and needs fonts to see text
pacman -S --noconfirm --needed labwc wlr-randr wtype grim noto-fonts mesa xkeyboard-config >>/out/pacman.txt 2>&1
useradd -m -s /bin/bash tester
su - tester -c "sh /tests/container/as-tester.sh" >/out/as-tester.txt 2>&1 || echo "as-tester failed: $?" >> /out/as-tester.txt
echo done > /out/finished
