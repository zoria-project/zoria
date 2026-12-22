#!/bin/sh
# install.sh — NOX for one user, without root: the program in ~/.local/bin, its menu entry and its icon.
#   ./install.sh              build and install
#   ./install.sh --uninstall  take those three files away again (your settings and journal stay)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bin="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/nox.desktop"
icon="$data/icons/hicolor/scalable/apps/nox.svg"
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$bin/nox" "$entry" "$icon"
    echo "NOX is taken away. Your settings and journal are where they were."
    exit 0
fi
sh "$here/build.sh" "$here/bin"
mkdir -p "$bin" "$(dirname "$entry")" "$(dirname "$icon")"
install -m755 "$here/bin/nox" "$bin/nox"
sed "s|^Exec=.*|Exec=$bin/nox %F|" "$here/packaging/nox.desktop" > "$entry"
install -m644 "$here/packaging/nox.svg" "$icon"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" >/dev/null 2>&1 || true
echo "NOX is installed: $bin/nox (in the application menu as NOX)."
case ":$PATH:" in *":$bin:"*) ;; *) echo "Note: $bin is not on your PATH; the menu entry starts it all the same." ;; esac
