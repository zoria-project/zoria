#!/bin/sh
# ReviSH installer for Hyprland, Wayfire and labwc. Everything it does is described by:  ./install.sh --help
#
#   ./install.sh               check, set up your user, print the root commands
#   ./install.sh --check       only report what is installed and what is missing
#   ./install.sh --system      also run the root commands with sudo
#   ./install.sh --uninstall   remove the ReviSH parts again
#
# The installer is part of ReviSH's own program (tools/helper, C++): a checkout builds it first (c++ and nothing else).
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
if [ ! -x "$here/bin/revish-helper" ] || [ -w "$here" ]; then
    command -v c++ >/dev/null 2>&1 || [ -x "$here/bin/revish-helper" ] || { echo "a C++ compiler is required to build ReviSH (sudo pacman -S --needed gcc)" >&2; exit 1; }
    sh "$here/scripts/build-helper.sh" --if-stale >&2 || { [ -x "$here/bin/revish-helper" ] || exit 1; }
fi
exec "$here/bin/revish-helper" install "$@"
