#!/bin/sh
# install.sh — TRAWL for one user, without root: the program in ~/.local/bin, its menu entry and its icon.
#   ./install.sh              build and install
#   ./install.sh --uninstall  take those three files away again (your bookmarks, history and settings stay)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bin="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/trawl.desktop"
icon="$data/icons/hicolor/scalable/apps/trawl.svg"
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$bin/trawl" "$entry" "$icon"
    echo "TRAWL is taken away. Your bookmarks, history and settings are where they were (~/.config/trawl, ~/.local/share/trawl)."
    exit 0
fi
sh "$here/build.sh" "$here/bin"
mkdir -p "$bin" "$(dirname "$entry")" "$(dirname "$icon")"
install -m755 "$here/bin/trawl" "$bin/trawl"
sed "s|^Exec=.*|Exec=$bin/trawl --open %u|" "$here/packaging/trawl.desktop" > "$entry"
install -m644 "$here/packaging/trawl.svg" "$icon"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" >/dev/null 2>&1 || true
echo "TRAWL is installed: $bin/trawl (in the application menu as TRAWL)."
case ":$PATH:" in *":$bin:"*) ;; *) echo "Note: $bin is not on your PATH; the menu entry starts it all the same." ;; esac
