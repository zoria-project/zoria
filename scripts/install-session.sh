#!/bin/sh
# install-session.sh — kept for old instructions: the installer at the top of the checkout does this and more.
#   install-session.sh [PRESET]   ->   ../install.sh [--preset PRESET]
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
[ -n "${1:-}" ] && exec sh "$root/install.sh" --preset "$1"
exec sh "$root/install.sh"
