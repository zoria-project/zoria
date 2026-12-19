#!/bin/sh
# The pinned Quickshell built for real, in a throwaway Arch container (downloads: the packages, then the pin's source;
# run it only when that is wanted). From the checkout:
#   podman run --rm -v "$PWD:/zoria:ro" -v "$PWD/tests/quickshell_pin_container.sh:/run.sh:ro" docker.io/library/archlinux:latest sh /run.sh
# Inside: the deps, then ZORIA's build-quickshell.sh exactly as a user would run it. Passed 2026-12-19 (0.3.2, Qt 6.12.1).
set -eu
pacman -Sy --noconfirm --needed git cmake ninja gcc pkgconf qt6-shadertools spirv-tools wayland-protocols cli11 vulkan-headers \
    qt6-base qt6-declarative qt6-svg qt6-wayland wayland libdrm libglvnd libpipewire libxcb mesa pam polkit jemalloc cpptrace >/tmp/pacman.log 2>&1 \
    || { tail -20 /tmp/pacman.log; exit 1; }
useradd -m builder
su builder -c 'sh /zoria/scripts/build-quickshell.sh --check; sh /zoria/scripts/build-quickshell.sh --fetch' 2>&1 | tail -40
su builder -c 'sh /zoria/scripts/build-quickshell.sh --check; ~/.local/share/zoria/quickshell/bin/qs --version'
