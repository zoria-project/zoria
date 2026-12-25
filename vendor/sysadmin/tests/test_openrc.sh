#!/bin/sh
# test_openrc.sh [SHOTS] — SYSADMIN as OpenRC's: with stand-ins for its tools, and, when RC=FOLDER holds an OpenRC installed
# there (DESTDIR, its sbin, bin and lib* put together under usr), once more with the real ones, in a private view of the
# system where systemd is not (bubblewrap). THEME=FILE, KEEP=1 as in the other tests.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out=${OUT:-${XDG_CACHE_HOME:-$HOME/.cache}/sysadmin-work}
[ -n "${KEEP:-}" ] || MAIN=tests/openrc.cpp NAME=openrc OPT=${OPT:--O0} sh "$here/build.sh" "$out"
fresh() { run=$(mktemp -d /tmp/saXXXXXX); mkdir -p "$run/home/.config" "$run/home/.local/state/zoria" "$run/run"; chmod 700 "$run/run"; [ -z "${THEME:-}" ] || cp "$THEME" "$run/home/.local/state/zoria/app-theme.json"; }
fresh
env -i PATH="$PATH" USER="${USER:-}" LANG=C.UTF-8 HOME="$run/home" XDG_RUNTIME_DIR="$run/run" SHELL=/bin/sh QT_QPA_PLATFORM=offscreen XDG_DATA_DIRS="${XDG_DATA_DIRS:-/usr/local/share:/usr/share}" timeout "${LIMIT:-90}" "$out/openrc" ${1:+"$1"}
[ -n "${RC:-}" ] || exit 0
echo "-- with OpenRC's own tools"
fresh
exec bwrap --ro-bind / / --overlay-src /usr --overlay-src "$RC/usr" --ro-overlay /usr --overlay-src /etc --overlay-src "$RC/etc" --ro-overlay /etc --dev /dev --proc /proc --tmpfs /run --dir /run/openrc --tmpfs /tmp --bind "$run" "$run" --unshare-pid --die-with-parent \
    --clearenv --setenv PATH /usr/bin:/usr/local/bin --setenv HOME "$run/home" --setenv USER "${USER:-}" --setenv SHELL /bin/sh --setenv LANG C.UTF-8 --setenv XDG_RUNTIME_DIR "$run/run" --setenv QT_QPA_PLATFORM offscreen --setenv REAL 1 -- timeout "${LIMIT:-90}" "$out/openrc"
