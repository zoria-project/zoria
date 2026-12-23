#!/bin/sh
# test_sysadmin.sh [SHOTS] — builds the window's test and runs it with no screen, in a home and a session of its own, a new
# folder in /tmp each time. THEME=FILE gives it a desktop's look, KEEP=1 takes the test as it was built last.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out=${OUT:-${XDG_CACHE_HOME:-$HOME/.cache}/sysadmin-work}
[ -n "${KEEP:-}" ] || MAIN=tests/drive.cpp NAME=drive OPT=${OPT:--O0} sh "$here/build.sh" "$out"
run=$(mktemp -d /tmp/saXXXXXX)
mkdir -p "$run/home/.config" "$run/home/.local/state/zoria" "$run/run"; chmod 700 "$run/run"
[ -z "${THEME:-}" ] || cp "$THEME" "$run/home/.local/state/zoria/app-theme.json"
exec env -i PATH="$PATH" USER="${USER:-}" LANG=C.UTF-8 HOME="$run/home" XDG_RUNTIME_DIR="$run/run" SHELL=/bin/sh QT_QPA_PLATFORM=offscreen SYSADMIN_MODELS="$run/home/models" \
    XDG_DATA_DIRS="${XDG_DATA_DIRS:-/usr/local/share:/usr/share}" timeout "${LIMIT:-170}" "$out/drive" ${1:+"$1"}
