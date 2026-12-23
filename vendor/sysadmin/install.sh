#!/bin/sh
# install.sh — SYSADMIN for one user, without root: the program in ~/.local/bin, its icon and its menu entry.
#   ./install.sh              build and install
#   ./install.sh --uninstall  take those files away again
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bin="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/sysadmin.desktop"
icon="$data/icons/hicolor/scalable/apps/sysadmin.svg"
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$bin/sysadmin" "$entry" "$icon"
    echo "SYSADMIN is taken away."
    exit 0
fi
sh "$here/build.sh" "$here/bin"
mkdir -p "$bin" "$(dirname "$entry")" "$(dirname "$icon")"
install -m755 "$here/bin/sysadmin" "$bin/sysadmin"
sed "s|^Exec=.*|Exec=$bin/sysadmin|" "$here/packaging/sysadmin.desktop" > "$entry"
install -m644 "$here/packaging/sysadmin.svg" "$icon"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" >/dev/null 2>&1 || true
echo "SYSADMIN is installed: $bin/sysadmin"
