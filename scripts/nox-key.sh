#!/bin/sh
# nox-key.sh HOST — ask for a hosted provider's key and put it in the Secret Service (PRESETS D45): the keyring, where
# LOCKET shows it, never a settings file. The key goes from the dialog straight into secret-tool; the shell never sees it.
# NOX reads it back with: secret-tool lookup service revish-nox host HOST
#   nox-key.sh HOST          ask and store        nox-key.sh --forget HOST     remove it
[ -z "${REVISH_TEST:-}" ] || { echo "nox-key.sh: inside a test; refusing to touch a keyring" >&2; exit 1; }
forget=""
[ "${1:-}" = "--forget" ] && { forget=1; shift; }
host=${1:-}
[ -n "$host" ] || { echo "usage: nox-key.sh [--forget] HOST" >&2; exit 2; }
command -v secret-tool >/dev/null 2>&1 || { echo "secret-tool is not installed (libsecret)" >&2; exit 1; }
if [ -n "$forget" ]; then exec secret-tool clear service revish-nox host "$host"; fi
if command -v kdialog >/dev/null 2>&1; then
    kdialog --title "NOX" --password "The key for $host (kept in your keyring)"
elif command -v zenity >/dev/null 2>&1; then
    zenity --password --title="NOX: the key for $host (kept in your keyring)"
else
    echo "no dialog to ask with (kdialog or zenity)" >&2; exit 1
fi | { IFS= read -r key || exit 1; [ -n "$key" ] || exit 1; printf '%s' "$key" | secret-tool store --label="NOX: key for $host" service revish-nox host "$host"; }
