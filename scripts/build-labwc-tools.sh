#!/bin/sh
# build-labwc-tools.sh [OUT_DIR] — labwc's workspace helper (integrations/labwc/workspaces.c, an ext-workspace-v1 client)
# into OUT_DIR/revish-workspaces; OUT_DIR is the checkout's bin/ unless given (the package builds it into its own tree).
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out="${1:-$root/bin}"
build=$(mktemp -d "${TMPDIR:-/tmp}/revish-labwc.XXXXXX")
trap 'rm -rf "$build"' EXIT
mkdir -p "$out"
xml=/usr/share/wayland-protocols/staging/ext-workspace/ext-workspace-v1.xml
wayland-scanner client-header "$xml" "$build/workspace.h"
wayland-scanner private-code "$xml" "$build/workspace.c"
cc -O2 -Wall -Wno-unused-parameter ${CFLAGS:-} -I"$build" "$root/integrations/labwc/workspaces.c" "$build/workspace.c" \
    $(pkg-config --cflags --libs wayland-client) ${LDFLAGS:-} -o "$out/revish-workspaces"
