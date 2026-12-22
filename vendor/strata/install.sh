#!/bin/sh
# install.sh — STRATA for one user, without root: the program in ~/.local/bin, its menu entry and its icon.
#   ./install.sh              build and install
#   ./install.sh --uninstall  take those three files away again (your days and your words stay)
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bin="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/strata.desktop"
icon="$data/icons/hicolor/scalable/apps/strata.svg"
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$bin/strata" "$entry" "$icon"
    echo "STRATA is taken away. Your days and your words are where they were."
    exit 0
fi
sh "$here/build.sh" "$here/bin"
mkdir -p "$bin" "$(dirname "$entry")" "$(dirname "$icon")"
install -m755 "$here/bin/strata" "$bin/strata"
sed "s|^Exec=.*|Exec=$bin/strata|" "$here/packaging/strata.desktop" > "$entry"
install -m644 "$here/packaging/strata.svg" "$icon"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" >/dev/null 2>&1 || true
echo "STRATA is installed: $bin/strata (in the application menu as STRATA)."
case ":$PATH:" in *":$bin:"*) ;; *) echo "Note: $bin is not on your PATH; the menu entry starts it all the same." ;; esac
