#!/bin/sh
# make.sh — the disk of the greeter test VM (tests/vm/run.py) from the current working tree: the zoria package, an Arch
# system configured in a rootless container (tests/vm/build-image.sh), exported and made into ext4 (.work/vm/disk.img).
# Downloads the Arch packages it needs (kept in the podman volume zoria-pkgcache for the next time).
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
vm="$root/.work/vm"
mkdir -p "$vm"
"$root/packaging/arch/build.sh" >/dev/null
pkg=$(ls -t "$root"/packaging/arch/zoria-*.pkg.tar.zst | head -n 1)
podman rm -f zoria-vm-build >/dev/null 2>&1 || true
podman run --name zoria-vm-build -v zoria-pkgcache:/var/cache/pacman/pkg -v "$pkg:/pkg/zoria.pkg.tar.zst:ro" \
    -v "$root/tests:/tests:ro" -v "$vm:/vm" docker.io/library/archlinux:latest sh /tests/vm/build-image.sh
podman export zoria-vm-build -o "$vm/rootfs.tar"
podman rm zoria-vm-build >/dev/null
rm -f "$vm/disk.img"
mkfs.ext4 -q -L zoria-vm -d "$vm/rootfs.tar" "$vm/disk.img" 6G
rm -f "$vm/rootfs.tar"
ls -la "$vm"
