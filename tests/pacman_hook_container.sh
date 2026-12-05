#!/bin/sh
# pacman_hook_container.sh — ReviSH's pacman hook on a real Hyprland update, in a throwaway rootless container
# (tests/container/pacman-hook.sh). Downloads Hyprland, base-devel and the hyprland-plugins sources. Results:
# .work/shots/pacman-hook/.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out="$root/.work/shots/pacman-hook"
rm -rf "$out" && mkdir -p "$out" && chmod 777 "$out"
podman run --rm -v revish-pkgcache:/var/cache/pacman/pkg -v "$root:/src:ro" -v "$out:/out" \
    docker.io/library/archlinux:latest sh /src/tests/container/pacman-hook.sh
cat "$out/result.txt"
