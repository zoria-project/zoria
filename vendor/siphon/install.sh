#!/bin/sh
# install.sh — SIPHON for one user, without root: the program in ~/.local/bin, its menu entry and its icon.
#   ./install.sh              build and install
#   ./install.sh --uninstall  take those three files away again (your settings stay)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bin="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/siphon.desktop"
icon="$data/icons/hicolor/scalable/apps/siphon.svg"
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$bin/siphon" "$entry" "$icon"
    echo "SIPHON is taken away. Your settings are where they were."
    exit 0
fi
sh "$here/build.sh" "$here/bin"
mkdir -p "$bin" "$(dirname "$entry")" "$(dirname "$icon")"
install -m755 "$here/bin/siphon" "$bin/siphon"
sed "s|^Exec=.*|Exec=$bin/siphon %u|" "$here/packaging/siphon.desktop" > "$entry"
install -m644 "$here/packaging/siphon.svg" "$icon"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" >/dev/null 2>&1 || true
echo "SIPHON is installed: $bin/siphon (in the application menu as SIPHON)."
case ":$PATH:" in *":$bin:"*) ;; *) echo "Note: $bin is not on your PATH; the menu entry starts it all the same." ;; esac
