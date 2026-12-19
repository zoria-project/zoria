#!/bin/sh
# install.sh — INDEX for one user, without root: the program in ~/.local/bin, its menu entry and its icon.
#   ./install.sh              build and install
#   ./install.sh --uninstall  take those three files away again (your pins and settings stay)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bin="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/index.desktop"
icon="$data/icons/hicolor/scalable/apps/index.svg"
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$bin/index" "$entry" "$icon"
    echo "INDEX is taken away. Your pins and settings are where they were (~/.config/index)."
    exit 0
fi
sh "$here/build.sh" "$here/bin"
mkdir -p "$bin" "$(dirname "$entry")" "$(dirname "$icon")"
install -m755 "$here/bin/index" "$bin/index"
sed "s|^Exec=.*|Exec=$bin/index %U|" "$here/packaging/index.desktop" > "$entry"
install -m644 "$here/packaging/index.svg" "$icon"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" >/dev/null 2>&1 || true
echo "INDEX is installed: $bin/index (in the application menu as INDEX)."
case ":$PATH:" in *":$bin:"*) ;; *) echo "Note: $bin is not on your PATH; the menu entry starts it all the same." ;; esac
