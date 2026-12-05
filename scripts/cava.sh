#!/bin/sh
# cava.sh — start cava with the shell's raw config, or report that it is missing.
command -v cava >/dev/null 2>&1 || { echo "NOCAVA"; exit 0; }
exec cava -p "$(dirname "$0")/cava.conf"
