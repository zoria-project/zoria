#!/bin/sh
# install.sh — Weles for one user, without root: the program in ~/.local/bin, its menu entry and its icon.
#   ./install.sh              build and install
#   ./install.sh --uninstall  take those three files away again (your settings, themes and sessions stay)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bin="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/weles.desktop"
icon="$data/icons/hicolor/scalable/apps/weles.svg"
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$bin/weles" "$entry" "$icon"
    echo "Weles is taken away. Your settings, themes and sessions are where they were (~/.config/weles)."
    exit 0
fi
sh "$here/build.sh" "$here/bin"
mkdir -p "$bin" "$(dirname "$entry")" "$(dirname "$icon")"
install -m755 "$here/bin/weles" "$bin/weles"
sed "s|^Exec=.*|Exec=$bin/weles %F|" "$here/packaging/weles.desktop" > "$entry"
install -m644 "$here/packaging/weles.svg" "$icon"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" >/dev/null 2>&1 || true
echo "Weles is installed: $bin/weles (in the application menu as Weles)."
case ":$PATH:" in *":$bin:"*) ;; *) echo "Note: $bin is not on your PATH; the menu entry starts it all the same." ;; esac
