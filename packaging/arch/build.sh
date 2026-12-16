#!/usr/bin/env bash
# Build the Arch package from the current working tree (what git would track: tracked and new files, not ignored ones):
#   packaging/arch/build.sh        -> packaging/arch/revish-<ver>-<rel>-x86_64.pkg.tar.zst
# Then install it yourself:  sudo pacman -U packaging/arch/revish-*.pkg.tar.zst
# Extra makepkg flags are passed through.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
ver=$(sed -n 's/^pkgver=//p' "$here/PKGBUILD")
name="revish-$ver"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir "$stage/$name"
# a tracked file deleted in the working tree is left out, as the next commit would leave it out
(cd "$root" && git ls-files -z --cached --others --exclude-standard | grep -zv '^packaging/arch/' |
    while IFS= read -r -d '' f; do if [ -e "$f" ] || [ -L "$f" ]; then printf '%s\0' "$f"; fi; done |
    xargs -0 cp -P --parents -t "$stage/$name")
tar -C "$stage" -czf "$here/$name.tar.gz" "$name"
cd "$here"
makepkg -f -d --cleanbuild "$@"
command -v namcap >/dev/null && namcap PKGBUILD revish-"$ver"-*-x86_64.pkg.tar.zst || true
ls -1 "$here"/revish-"$ver"-*-x86_64.pkg.tar.zst
