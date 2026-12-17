#!/bin/sh
# locket.sh — LOCKET's hands (PRESETS D43; services/Locket.qml): the passwords in the Secret Service (KWallet,
# gnome-keyring, or KeePassXC serving it) and the keys of ssh-agent and gpg. No cryptography of its own: secret-tool
# and busctl speak to the keyring, the kernel's /dev/urandom makes new passwords, wl-copy holds the clipboard.
#
# A secret never comes out of this script: it goes from the keyring through a pipe to the clipboard, or from the
# shell's password field on stdin to the keyring. Never an argument (arguments are readable in /proc), never a file,
# never a line on stdout or stderr. What this script prints is metadata and status words.
#
#   locket.sh items                       one JSON line per collection and per item: labels, attributes, times, locked
#   locket.sh copy SECS ATTR VALUE ...    the matching item's secret onto the clipboard, gone after SECS
#   locket.sh clear                       take a copied secret off the clipboard now
#   locket.sh store LABEL COLL ATTR VALUE ...            the secret on stdin into the keyring (same attributes: replaced)
#   locket.sh generate LEN SET SECS LABEL COLL ATTR VALUE ...   a new password into the keyring, then onto the clipboard
#   locket.sh lock COLLECTION ...         lock collections (unlocking is the keyring's own prompt, at the first copy)
#   locket.sh shards                      the keys: ssh-agent's, ~/.ssh/*.pub, gpg's (public data only)
#
# Test hooks, honoured only with REVISH_TEST=1: REVISH_LOCKET_CLIP names a stand-in for wl-copy; REVISH_SSH_DIR
# replaces ~/.ssh. A test session's GNUPGHOME, SSH_AUTH_SOCK and D-Bus are its own already.
set -u

SVC=org.freedesktop.secrets
OBJ=/org/freedesktop/secrets
pidf="${XDG_RUNTIME_DIR:-/tmp}/revish-locket-clip.pid"

say() { printf '%s\n' "$1"; }

clip_cmd() {
    if [ "${REVISH_TEST:-}" = 1 ] && [ -n "${REVISH_LOCKET_CLIP:-}" ]; then
        printf '%s' "$REVISH_LOCKET_CLIP"
        return 0
    fi
    command -v wl-copy >/dev/null 2>&1 || return 1
    # without --sensitive a clipboard history (cliphist, Klipper, CopyQ) would keep the secret: then nothing is copied
    wl-copy --help 2>&1 | grep -q -- '--sensitive' || return 1
    printf 'wl-copy --sensitive --foreground'
}

# the holder of a copied secret: the clipboard empties when it goes, and only if the secret is still what is on it
stop_holder() {
    [ -f "$pidf" ] || return 0
    p=$(cat "$pidf" 2>/dev/null)
    rm -f "$pidf"
    [ -n "$p" ] && [ -r "/proc/$p/cmdline" ] && tr '\0' ' ' <"/proc/$p/cmdline" | grep -q 'wl-copy\|locket' && kill "$p" 2>/dev/null
    return 0
}

# hold SECS: what is in $pw goes onto the clipboard (through a pipe; printf is the shell's own, no new process sees it)
hold() {
    secs=$1
    cmd=$(clip_cmd) || { pw=""; say "failed no-clipboard"; return 3; }
    stop_holder
    # shellcheck disable=SC2086
    printf '%s' "$pw" | $cmd &
    c=$!
    pw=""
    echo "$c" >"$pidf"
    # "copied" only once wl-copy holds the selection (its offer carries the password manager's hint): said before,
    # a paste right away still gave the last copy (tests/locket_panel.py). The types are listed, the secret not read.
    i=0
    while [ -z "${REVISH_LOCKET_CLIP:-}" ] && [ "$i" -lt 30 ] && kill -0 "$c" 2>/dev/null && ! wl-paste --list-types 2>/dev/null | grep -qx 'x-kde-passwordManagerHint'; do
        sleep 0.1
        i=$((i + 1))
    done
    say "copied $secs"
    i=0
    while [ "$i" -lt "$secs" ] && kill -0 "$c" 2>/dev/null; do
        sleep 1
        i=$((i + 1))
    done
    kill "$c" 2>/dev/null
    [ "$(cat "$pidf" 2>/dev/null)" = "$c" ] && rm -f "$pidf"
    say "cleared"
}

prop() { busctl --user --json=short get-property "$SVC" "$1" "$2" $3 2>/dev/null | tr '\n' ',' | sed 's/,$//'; }

case "${1:-}" in
items)
    found=$(busctl --user --json=short call "$SVC" "$OBJ" org.freedesktop.Secret.Service SearchItems 'a{ss}' 0 2>/dev/null) || {
        say '{"service":false}'
        exit 0
    }
    say '{"service":true}'
    for c in $(busctl --user --json=short get-property "$SVC" "$OBJ" org.freedesktop.Secret.Service Collections 2>/dev/null | grep -o '"/[^"]*"' | tr -d '"'); do
        printf '{"collection":"%s","props":[%s]}\n' "$c" "$(prop "$c" org.freedesktop.Secret.Collection "Label Locked")"
    done
    for i in $(printf '%s' "$found" | grep -o '"/[^"]*"' | tr -d '"'); do
        printf '{"item":"%s","props":[%s]}\n' "$i" "$(prop "$i" org.freedesktop.Secret.Item "Label Attributes Created Modified Locked")"
    done
    ;;
copy)
    secs=$2
    shift 2
    pw=$(secret-tool lookup -- "$@" 2>/dev/null) || pw=""
    [ -n "$pw" ] || { say "failed lookup"; exit 3; }
    hold "$secs"
    ;;
clear)
    stop_holder
    say "cleared"
    ;;
store)
    label=$2
    coll=$3
    shift 3
    if [ -n "$coll" ]; then
        secret-tool store --label="$label" --collection="$coll" -- "$@" 2>/dev/null
    else
        secret-tool store --label="$label" -- "$@" 2>/dev/null
    fi && say "stored" || { say "failed store"; exit 3; }
    ;;
generate)
    len=$2
    set_=$3
    secs=$4
    label=$5
    coll=$6
    shift 6
    case "$set_" in
    symbols) chars='A-Za-z0-9!#%+=?@_.,:-' ;;
    *) chars='A-Za-z0-9' ;;
    esac
    # the kernel's randomness; tr keeps only the allowed characters (no remainder bias), head takes LEN of them
    pw=$(LC_ALL=C tr -dc "$chars" </dev/urandom 2>/dev/null | head -c "$len")
    [ "${#pw}" -eq "$len" ] || { pw=""; say "failed generate"; exit 3; }
    if [ -n "$coll" ]; then
        printf '%s' "$pw" | secret-tool store --label="$label" --collection="$coll" -- "$@" 2>/dev/null
    else
        printf '%s' "$pw" | secret-tool store --label="$label" -- "$@" 2>/dev/null
    fi || { pw=""; say "failed store"; exit 3; }
    say "stored"
    hold "$secs"
    ;;
lock)
    shift
    [ "$#" -gt 0 ] || exit 0
    busctl --user call "$SVC" "$OBJ" org.freedesktop.Secret.Service Lock ao "$#" "$@" >/dev/null 2>&1 && say "locked" || say "failed lock"
    ;;
shards)
    dir="$HOME/.ssh"
    [ "${REVISH_TEST:-}" = 1 ] && [ -n "${REVISH_SSH_DIR:-}" ] && dir=$REVISH_SSH_DIR
    say "#agent"
    if command -v ssh-add >/dev/null 2>&1; then
        ssh-add -l -E sha256 2>/dev/null
        say "#agent-rc $?"
    fi
    for f in "$dir"/*.pub; do
        [ -f "$f" ] || continue
        n=$(basename "$f" .pub)
        if [ -f "${f%.pub}" ]; then has=private; else has=public; fi
        printf '#pub\t%s\t%s\n' "$n" "$has"
        ssh-keygen -l -E sha256 -f "$f" 2>/dev/null
    done
    if command -v gpg >/dev/null 2>&1; then
        say "#gpg"
        gpg --batch --no-auto-check-trustdb --with-colons --fixed-list-mode --list-keys 2>/dev/null | grep -E '^(pub|sub|fpr|uid):'
        say "#gpgsec"
        gpg --batch --no-auto-check-trustdb --with-colons --fixed-list-mode --list-secret-keys 2>/dev/null | grep -E '^(sec|ssb):'
    fi
    say "#end"
    ;;
*)
    echo "usage: locket.sh items | copy SECS ATTR VALUE ... | clear | store LABEL COLL ATTR VALUE ... | generate LEN SET SECS LABEL COLL ATTR VALUE ... | lock COLL ... | shards" >&2
    exit 2
    ;;
esac
