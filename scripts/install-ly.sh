#!/bin/sh
# install-ly.sh — stage a ReviSH Ly login look and print the commands that install it (they need root; this script does not).
#
#   install-ly.sh PRESET      PRESET: mainframe-green, vga-blue, progman, drawers, slab-workspace (or the internal ids)
#
# It writes a COMPLETE config.ini from scratch (a plain screen with a big clock in the preset's colours) that replaces the whole
# file; your own settings (battery id, power commands and keys, numlock, auth_fails, custom commands) are carried over from the
# config.ini that is installed now. The language file for the two prompts is built from /etc/ly/lang/en.ini. Nothing in /etc is touched.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
preset="${1:-}"
[ -n "$preset" ] || { echo "usage: install-ly.sh PRESET" >&2; exit 1; }
[ -r /etc/ly/config.ini ] || { echo "Ly is not installed (no /etc/ly/config.ini)" >&2; exit 1; }
stage=$(mktemp -d)
helper="$root/bin/revish-helper"
[ -x "$helper" ] || sh "$root/scripts/build-helper.sh" >/dev/null
lang=$("$helper" adapter ly stage "$preset" "$stage")
stamp=$(date +%Y%m%d-%H%M%S)
echo "staged in $stage:"; ls "$stage" | sed 's/^/   /'
echo
echo "Install (run these yourself):"
echo "  sudo cp -a /etc/ly/config.ini /etc/ly/config.ini.pre-revish-$stamp.bak"
echo "  sudo install -m 644 $stage/config.ini /etc/ly/config.ini"
[ "$lang" = en ] || echo "  sudo install -m 644 $stage/$lang.ini /etc/ly/lang/$lang.ini"
echo
echo "The new look appears on the next Ly screen (log out). To go back: sudo cp -a /etc/ly/config.ini.pre-revish-$stamp.bak /etc/ly/config.ini"
