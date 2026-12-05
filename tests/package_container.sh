#!/bin/sh
# package_container.sh — the revish package on a fresh Arch Linux, in a throwaway rootless container: pacman installs it
# with what it depends on, a new user runs revish-setup --labwc, the labwc session starts from its own autostart (headless,
# software rendering) and shows the welcome, and the packaged greeter logs in against tests/mock_greetd.py.
#
#   sh tests/package_container.sh       (build the package first: packaging/arch/build.sh)
#
# Results and pictures: .work/shots/container/. Nothing touches this machine outside that folder.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
pkg=$(ls -t "$root"/packaging/arch/revish-*.pkg.tar.zst | head -n 1)
out="$root/.work/shots/container"
rm -rf "$out" && mkdir -p "$out" && chmod 777 "$out"
podman run --rm -v "$pkg:/pkg/revish.pkg.tar.zst:ro" -v "$root/tests:/tests:ro" -v "$out:/out" \
    docker.io/library/archlinux:latest sh /tests/container/inside.sh
ls "$out"
