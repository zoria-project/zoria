#!/bin/sh
# install.sh — SCRIM for one user, without root: the program in ~/.local/bin, its menu entry and its icon.
#   ./install.sh              build and install
#   ./install.sh --uninstall  take the program, its menu entry and its icon away again (your pictures and settings stay)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bin="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/scrim.desktop"
icon="$data/icons/hicolor/scalable/apps/scrim.svg"
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$bin/scrim" "$entry" "$icon"
    echo "SCRIM is taken away. Your pictures and settings are where they were."
    exit 0
fi
sh "$here/build.sh" "$here/bin"
mkdir -p "$data/scrim/scenes"
cp -r "$here/scenes/." "$data/scrim/scenes/"
mkdir -p "$bin" "$(dirname "$entry")" "$(dirname "$icon")"
install -m755 "$here/bin/scrim" "$bin/scrim"
sed "s|^Exec=.*|Exec=$bin/scrim|" "$here/packaging/scrim.desktop" > "$entry"
install -m644 "$here/packaging/scrim.svg" "$icon"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" >/dev/null 2>&1 || true
echo "SCRIM is installed: $bin/scrim (in the application menu as SCRIM)."
case ":$PATH:" in *":$bin:"*) ;; *) echo "Note: $bin is not on your PATH; the menu entry starts it all the same." ;; esac
