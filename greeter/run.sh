#!/bin/sh
# run.sh — the greeter itself, inside the greeter's labwc (start.sh).
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
export QT_QPA_PLATFORM=wayland QT_WAYLAND_DISABLE_WINDOWDECORATION=1
exec qs -p "$here"
