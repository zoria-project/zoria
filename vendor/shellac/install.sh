#!/bin/sh
# install.sh — SHELLAC for one user, without root: the program in ~/.local/bin, its menu entry and its icon.
#   ./install.sh              build and install
#   ./install.sh --uninstall  take those three files away again (your library, playlists and settings stay)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bin="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/shellac.desktop"
icon="$data/icons/hicolor/scalable/apps/shellac.svg"
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$bin/shellac" "$entry" "$icon"
    echo "SHELLAC is taken away. Your library, playlists and settings are where they were."
    exit 0
fi
sh "$here/build.sh" "$here/bin"
mkdir -p "$bin" "$(dirname "$entry")" "$(dirname "$icon")"
install -m755 "$here/bin/shellac" "$bin/shellac"
sed "s|^Exec=.*|Exec=$bin/shellac %F|" "$here/packaging/shellac.desktop" > "$entry"
install -m644 "$here/packaging/shellac.svg" "$icon"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" >/dev/null 2>&1 || true
echo "SHELLAC is installed: $bin/shellac (in the application menu as SHELLAC)."
case ":$PATH:" in *":$bin:"*) ;; *) echo "Note: $bin is not on your PATH; the menu entry starts it all the same." ;; esac
