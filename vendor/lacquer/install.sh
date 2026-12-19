#!/bin/sh
# install.sh — LACQUER for one user, without root: the program in ~/.local/bin, its menu entry and its icon.
#   ./install.sh              build and install
#   ./install.sh --uninstall  take those three files away again (your library, playlists and settings stay)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bin="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/lacquer.desktop"
icon="$data/icons/hicolor/scalable/apps/lacquer.svg"
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$bin/lacquer" "$entry" "$icon"
    echo "LACQUER is taken away. Your library, playlists and settings are where they were."
    exit 0
fi
sh "$here/build.sh" "$here/bin"
mkdir -p "$bin" "$(dirname "$entry")" "$(dirname "$icon")"
install -m755 "$here/bin/lacquer" "$bin/lacquer"
sed "s|^Exec=.*|Exec=$bin/lacquer %F|" "$here/packaging/lacquer.desktop" > "$entry"
install -m644 "$here/packaging/lacquer.svg" "$icon"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" >/dev/null 2>&1 || true
echo "LACQUER is installed: $bin/lacquer (in the application menu as LACQUER)."
case ":$PATH:" in *":$bin:"*) ;; *) echo "Note: $bin is not on your PATH; the menu entry starts it all the same." ;; esac
