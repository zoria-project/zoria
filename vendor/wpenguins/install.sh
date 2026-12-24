#!/bin/sh
# install.sh: WPenguins for one user, without root: the program in ~/.local/bin, its menu entry and its icon.
#   ./install.sh              build and install
#   ./install.sh --uninstall  take them away again
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
bin="${XDG_BIN_HOME:-$HOME/.local/bin}"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
entry="$data/applications/wpenguins.desktop"
icon="$data/icons/hicolor/scalable/apps/wpenguins.svg"
if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$bin/wpenguins" "$entry" "$icon"
    echo "WPenguins is taken away."
    exit 0
fi
sh "$here/build.sh" "$here/bin"
mkdir -p "$bin" "$(dirname "$entry")" "$(dirname "$icon")"
install -m755 "$here/bin/wpenguins" "$bin/wpenguins"
sed "s|^Exec=.*|Exec=$bin/wpenguins --toggle|" "$here/packaging/wpenguins.desktop" > "$entry"
[ ! -e "$here/packaging/wpenguins.svg" ] || install -m644 "$here/packaging/wpenguins.svg" "$icon"
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$data/applications" >/dev/null 2>&1 || true
echo "WPenguins is installed: $bin/wpenguins (in the application menu; a second click calls them in)."
case ":$PATH:" in *":$bin:"*) ;; *) echo "Note: $bin is not on your PATH; the menu entry starts it all the same." ;; esac
