#!/bin/sh
# locket-files.sh — LOCKET locks, unlocks, signs and checks files (ROADMAP 21, PRESETS D43): what a right click on a
# file offers. gpg does all of it; there is no cryptography of LOCKET's own. Nothing is ever deleted or overwritten:
# a locked copy is written beside the file (NAME.gpg), an unlocked one beside the .gpg, a signature as NAME.sig, and
# when that name is taken the new file gets " (2)", " (3)"...
#
# LOCKET's key is a gpg key of its own, made once on your say-so (`key --make`; its passphrase is asked by gpg-agent's
# own pinentry, which can keep it in your keyring). Files are locked for that key, so you can always open them, and for
# anyone else whose public key gpg has (`--for`).
#
#   locket-files.sh key                       LOCKET's key: one JSON line {fp, uid, created} or {} when there is none
#   locket-files.sh key --make                make it (asks for a passphrase through pinentry)
#   locket-files.sh lock [--for FP]... FILE...        NAME.gpg beside each (for LOCKET's key and every FP)
#   locket-files.sh lock --password FILE...           NAME.gpg for a password only (gpg asks for it)
#   locket-files.sh unlock FILE.gpg...        the plain file back beside it
#   locket-files.sh sign FILE...              a detached NAME.sig with LOCKET's key
#   locket-files.sh verify FILE...            who signed it: one JSON line each {file, state, signer, fp, trust, note}
#   locket-files.sh import FILE | -           add someone's public key (a file, or stdin)
#   locket-files.sh recipients                the public keys a file can be locked for: one JSON line each {fp, uid}
#   ... --notify                              also say the outcome in a desktop notification (the file manager's action)
#
# Every action prints one line a file: "ok <what> <result path>" or "error <what>: <why>". Exit 0 when all went well.
# Inside a test (ZORIA_TEST=1) it refuses to run without a GNUPGHOME of the test's own, and makes its key without a
# passphrase; it never touches ~/.gnupg there.
set -u
LC_ALL=C; export LC_ALL
UID_NAME="ZORIA LOCKET"

if [ "${ZORIA_TEST:-}" = 1 ]; then
    case "${GNUPGHOME:-}" in
        ""|"$HOME/.gnupg"|"$HOME/.gnupg/") echo "locket-files.sh: inside a test without a GNUPGHOME of its own; refusing" >&2; exit 1 ;;
    esac
fi
command -v gpg >/dev/null 2>&1 || { echo "error: gpg is not installed"; exit 1; }

notify=""
json() { printf '%s' "$1" | sed 's/\\/\\\\/g; s/"/\\"/g' | tr -d '\n\r'; }
tell() {            # tell SUMMARY BODY
    [ -n "$notify" ] && command -v notify-send >/dev/null 2>&1 && notify-send -a LOCKET -i locket "$1" "${2:-}" 2>/dev/null
    return 0
}
# a name beside the original that is not taken yet
free() {
    f=$1
    [ -e "$f" ] || { printf '%s' "$f"; return; }
    dir=$(dirname -- "$f"); base=$(basename -- "$f")
    case "$base" in
        *.*) stem=${base%.*}; ext=.${base##*.} ;;
        *) stem=$base; ext="" ;;
    esac
    n=2
    while [ -e "$dir/$stem ($n)$ext" ]; do n=$((n + 1)); done
    printf '%s' "$dir/$stem ($n)$ext"
}
own_fp() {          # the key made in LOCKET's window is "LOCKET"; one made here, or before LOCKET was a program of its own, "ZORIA LOCKET"
    for name in LOCKET "$UID_NAME"; do
        own=$(gpg --batch --with-colons --list-secret-keys "=$name" 2>/dev/null | awk -F: '$1 == "sec" { ok = $2 !~ /[er]/ } $1 == "fpr" && ok { print $10; exit }')
        [ -z "$own" ] || { printf '%s\n' "$own"; return; }
    done
}
uid_of() { gpg --batch --with-colons --list-keys "$1" 2>/dev/null | awk -F: '$1 == "uid" { print $10; exit }'; }

cmd=${1:-}; [ $# -gt 0 ] && shift
# options first, then the files
for_keys=""; password=""; make=""; files=0
while [ $# -gt 0 ]; do
    case "$1" in
        --notify) notify=1 ;;
        --for) shift; for_keys="$for_keys ${1:-}" ;;
        --password) password=1 ;;
        --make) make=1 ;;
        --) shift; break ;;
        *) break ;;
    esac
    shift
done

failed=0
case "$cmd" in
key)
    fp=$(own_fp)
    if [ -z "$fp" ] && [ -n "$make" ]; then
        if [ "${ZORIA_TEST:-}" = 1 ]; then gpg --batch --quiet --pinentry-mode loopback --passphrase '' --quick-generate-key "$UID_NAME" default default never 2>/dev/null
        else gpg --quiet --quick-generate-key "$UID_NAME" default default never; fi
        fp=$(own_fp)
        [ -n "$fp" ] && tell "LOCKET has its key" "Files can be locked and signed now." || { echo "error key: gpg made no key"; tell "LOCKET's key was not made" ""; exit 1; }
    fi
    if [ -n "$fp" ]; then
        created=$(gpg --batch --with-colons --list-secret-keys "$fp" 2>/dev/null | awk -F: '$1 == "sec" { print $6; exit }')
        printf '{"fp":"%s","uid":"%s","created":%s}\n' "$fp" "$(json "$(uid_of "$fp")")" "${created:-0}"
    else printf '{}\n'; fi
    ;;
recipients)
    gpg --batch --with-colons --list-keys 2>/dev/null | awk -F: '
        $1 == "pub" { ok = ($2 != "r" && $2 != "e" && $2 != "d" && $12 ~ /E/); fp = ""; next }
        $1 == "fpr" && fp == "" { fp = $10; next }
        $1 == "uid" && ok && fp != "" { gsub(/\\/, "\\\\", $10); gsub(/"/, "\\\"", $10); printf "{\"fp\":\"%s\",\"uid\":\"%s\"}\n", fp, $10; ok = 0 }'
    ;;
import)
    src=${1:--}
    if [ "$src" = "-" ]; then out=$(gpg --batch --import 2>&1); else out=$(gpg --batch --import -- "$src" 2>&1); fi
    if printf '%s' "$out" | grep -qE 'imported: [1-9]|unchanged: [1-9]'; then
        who=$(printf '%s\n' "$out" | sed -n 's/^gpg: key [0-9A-F]*: public key "\(.*\)" imported$/\1/p; s/^gpg: key [0-9A-F]*: "\(.*\)" not changed$/\1/p' | head -1)
        echo "ok import ${who:-a key}"; tell "Key added" "${who:-}"
    else echo "error import: no public key in that"; tell "No key was added" "That holds no public key."; exit 1; fi
    ;;
lock)
    [ $# -gt 0 ] || { echo "error lock: no file"; exit 2; }
    if [ -z "$password" ]; then
        fp=$(own_fp)
        [ -n "$fp" ] || { echo "error lock: LOCKET has no key yet (LOCKET → Keys → Add → LOCKET's own key)"; tell "LOCKET has no key yet" "In LOCKET: Keys → Add → LOCKET's own key."; exit 3; }
        set_r="-r $fp"
        for k in $for_keys; do
            [ -n "$(uid_of "$k")" ] || { echo "error lock: no public key $k"; exit 1; }
            set_r="$set_r -r $k"
        done
    fi
    for f in "$@"; do
        [ -f "$f" ] || { echo "error lock: $f is not a file"; failed=1; continue; }
        out=$(free "$f.gpg")
        if [ -n "$password" ]; then
            if [ "${ZORIA_TEST:-}" = 1 ] && [ -n "${ZORIA_LOCKET_TEST_PASSWORD:-}" ]; then
                gpg --batch --yes --quiet --pinentry-mode loopback --passphrase "$ZORIA_LOCKET_TEST_PASSWORD" --symmetric --cipher-algo AES256 -o "$out" -- "$f" 2>/dev/null
            else gpg --quiet --symmetric --cipher-algo AES256 -o "$out" -- "$f"; fi
        else
            # shellcheck disable=SC2086
            gpg --batch --quiet --trust-model always $set_r --encrypt -o "$out" -- "$f" 2>/dev/null
        fi
        if [ -s "$out" ]; then files=$((files + 1)); echo "ok lock $out"
        else rm -f -- "$out"; echo "error lock: gpg did not lock $f"; failed=1; fi
    done
    [ "$failed" = 0 ] && tell "Locked" "$files file(s): a .gpg copy beside each; the originals are untouched." || tell "Not everything was locked" ""
    ;;
unlock)
    [ $# -gt 0 ] || { echo "error unlock: no file"; exit 2; }
    for f in "$@"; do
        [ -f "$f" ] || { echo "error unlock: $f is not a file"; failed=1; continue; }
        case "$f" in *.gpg|*.pgp|*.asc) plain=${f%.*} ;; *) plain="$f.unlocked" ;; esac
        out=$(free "$plain")
        if [ "${ZORIA_TEST:-}" = 1 ] && [ -n "${ZORIA_LOCKET_TEST_PASSWORD:-}" ]; then
            gpg --batch --quiet --pinentry-mode loopback --passphrase "$ZORIA_LOCKET_TEST_PASSWORD" --decrypt -o "$out" -- "$f" 2>/dev/null
        else gpg --quiet --decrypt -o "$out" -- "$f" 2>/dev/null; fi
        if [ $? -eq 0 ] && [ -e "$out" ]; then files=$((files + 1)); echo "ok unlock $out"
        else rm -f -- "$out"; echo "error unlock: $f could not be opened (not locked for a key here, or the wrong password)"; failed=1; fi
    done
    [ "$failed" = 0 ] && tell "Unlocked" "$files file(s), beside the locked ones." || tell "Could not unlock" "Not locked for a key on this computer, or the wrong password."
    ;;
sign)
    [ $# -gt 0 ] || { echo "error sign: no file"; exit 2; }
    fp=$(own_fp)
    [ -n "$fp" ] || { echo "error sign: LOCKET has no key yet (LOCKET → Keys → Add → LOCKET's own key)"; tell "LOCKET has no key yet" "In LOCKET: Keys → Add → LOCKET's own key."; exit 3; }
    for f in "$@"; do
        [ -f "$f" ] || { echo "error sign: $f is not a file"; failed=1; continue; }
        out=$(free "$f.sig")
        if [ "${ZORIA_TEST:-}" = 1 ]; then gpg --batch --quiet --pinentry-mode loopback --passphrase '' -u "$fp" --detach-sign -o "$out" -- "$f" 2>/dev/null
        else gpg --quiet -u "$fp" --detach-sign -o "$out" -- "$f"; fi
        if [ -s "$out" ]; then files=$((files + 1)); echo "ok sign $out"
        else rm -f -- "$out"; echo "error sign: gpg did not sign $f"; failed=1; fi
    done
    [ "$failed" = 0 ] && tell "Signed" "$files file(s): a .sig beside each." || tell "Not everything was signed" ""
    ;;
verify)
    [ $# -gt 0 ] || { echo "error verify: no file"; exit 2; }
    for f in "$@"; do
        # a signature file, a file with its signature beside it, or a signed .gpg
        sig=""; data=""
        case "$f" in
            *.sig|*.asc) sig=$f; data=${f%.*} ;;
            *) if [ -f "$f.sig" ]; then sig="$f.sig"; data=$f; elif [ -f "$f.asc" ]; then sig="$f.asc"; data=$f; fi ;;
        esac
        if [ -n "$sig" ] && [ -f "$data" ]; then st=$(gpg --batch --status-fd 1 --verify -- "$sig" "$data" 2>/dev/null)
        else st=$(gpg --batch --status-fd 1 --verify -- "$f" 2>/dev/null) || st=${st:-$(gpg --batch --status-fd 1 --decrypt -o /dev/null -- "$f" 2>/dev/null)}; fi
        fp=$(printf '%s\n' "$st" | awk '$2 == "VALIDSIG" { print $3; exit }')
        signer=$(printf '%s\n' "$st" | awk '$2 == "GOODSIG" || $2 == "EXPSIG" || $2 == "EXPKEYSIG" || $2 == "REVKEYSIG" || $2 == "BADSIG" { $1 = $2 = $3 = ""; sub(/^ +/, ""); print; exit }')
        state=none; note="no signature was found for it"
        if printf '%s\n' "$st" | grep -q ' BADSIG '; then state=bad; note="the signature does not match: the file was changed, or it is another file's"
        elif printf '%s\n' "$st" | grep -q ' REVKEYSIG '; then state=revoked; note="signed with a key that was revoked"
        elif printf '%s\n' "$st" | grep -qE ' (EXPKEYSIG|EXPSIG) '; then state=expired; note="signed with a key, or a signature, that has expired"
        elif printf '%s\n' "$st" | grep -q ' GOODSIG '; then state=good; note="the signature matches"
        elif printf '%s\n' "$st" | grep -q ' ERRSIG '; then state=unknown; note="signed with a key this computer does not have"
            fp=$(printf '%s\n' "$st" | awk '$2 == "ERRSIG" { print $(NF); exit }')
        fi
        trust=$(printf '%s\n' "$st" | awk '$2 ~ /^TRUST_/ { print tolower(substr($2, 7)); exit }')
        [ "$state" != good ] && [ "$state" != none ] && failed=1
        [ "$state" = none ] && failed=1
        printf '{"file":"%s","state":"%s","signer":"%s","fp":"%s","trust":"%s","note":"%s"}\n' "$(json "$f")" "$state" "$(json "$signer")" "$fp" "${trust:-}" "$(json "$note")"
        case "$state" in
            good) tell "Signature matches" "$(basename -- "$f"): $signer${trust:+ · trust: $trust}" ;;
            *) tell "Signature: $state" "$(basename -- "$f"): $note${signer:+ · $signer}" ;;
        esac
    done
    ;;
*)
    echo "usage: locket-files.sh key [--make] | lock [--for FP]... [--password] FILE... | unlock FILE... | sign FILE... | verify FILE... | import FILE|- | recipients  [--notify]" >&2
    exit 2 ;;
esac
exit "$failed"
