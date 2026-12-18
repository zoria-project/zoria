#!/bin/sh
# sync-live.sh — bring the running ZORIA checkout up to this one (a sibling checkout at the same commit), keeping the
# session's settings: zoria-helper sync-live (tools/helper/synclive.cpp), built first when its sources are newer.
#   sh scripts/sync-live.sh [DEST] [--list|--check] [--plain] [--sddm] [--preset-fonts] [--fish-only|--fs-only [--sonar]|
#                            --weles-only|--panel-update|--roadmap-update|--desktop-update|--desktop-menu|--repair-qml|
#                            --repair-login DEST]
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
sh "$root/scripts/build-helper.sh" --if-stale >&2
exec "$root/bin/zoria-helper" sync-live "$@"
