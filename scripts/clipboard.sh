#!/bin/sh
# clipboard.sh — clipboard history with whichever backend is available:
# cliphist (+ wl-clipboard), CopyQ (server must be running) or Klipper (D-Bus).
#
#   clipboard.sh backend      -> cliphist | copyq | klipper | none
#   clipboard.sh list         -> "<id><TAB><preview>" per entry, newest first
#   clipboard.sh thumbnail <id> -> one small base64 PNG (cliphist only)
#   clipboard.sh text <id>    -> the whole entry, when it is text
#   clipboard.sh copy <id>    -> put entry back into the clipboard
#   clipboard.sh delete <id>
#   clipboard.sh clear
detect() {
    if command -v cliphist >/dev/null 2>&1 && command -v wl-copy >/dev/null 2>&1; then echo cliphist
    elif command -v copyq >/dev/null 2>&1 && copyq eval 1 >/dev/null 2>&1; then echo copyq
    elif dbus-send --session --print-reply --dest=org.kde.klipper /klipper org.kde.klipper.klipper.getClipboardContents >/dev/null 2>&1; then echo klipper
    else echo none
    fi
}

klip() { m=$1; shift; dbus-send --session --print-reply=literal --dest=org.kde.klipper /klipper "org.kde.klipper.klipper.$m" "$@" 2>/dev/null; }

b=$(detect)
case "$1" in
backend) echo "$b" ;;
list)
    case "$b" in
    cliphist)
        # Some cliphist versions print WebP's raw RIFF header as a text preview.
        cliphist list | head -n 150 | LC_ALL=C awk -F '\t' '
            /^[0-9]+\tRIFF.{4,16}WEBPVP8/ { print $1 "\t[[ binary data webp ]]"; next }
            { print }
        ' ;;
    copyq) copyq eval -- 'var n = Math.min(size(), 150); for (var i = 0; i < n; ++i) print(i + "\t" + str(read(i)).replace(/\s+/g, " ").substring(0, 300) + "\n")' ;;
    klipper)
        i=0
        while [ $i -lt 50 ]; do
            item=$(klip getClipboardHistoryItem int32:$i)
            [ -z "$(printf '%s' "$item" | tr -d ' \n')" ] && break
            printf '%s\t%s\n' "$i" "$(printf '%s' "$item" | tr '\n\t' '  ' | sed 's/^ *//' | cut -c1-300)"
            i=$((i + 1))
        done ;;
    esac ;;
thumbnail)
    [ "$b" = cliphist ] || exit 1
    case "$2" in ''|*[!0-9]*) exit 2 ;; esac
    printf '%s\t\n' "$2" | cliphist decode | "$(dirname "$0")/../bin/zoria-imaging" clip-thumbnail ;;
text)                                          # as it is, at most 1 MiB; it goes nowhere but to stdout
    case "$2" in ''|*[!0-9]*) exit 2 ;; esac
    case "$b" in
    cliphist) printf '%s\t\n' "$2" | cliphist decode | head -c 1048576 ;;
    copyq) copyq read "$2" | head -c 1048576 ;;
    klipper) klip getClipboardHistoryItem int32:"$2" | sed '1s/^   //' | head -c 1048576 ;;
    esac ;;
copy)
    case "$b" in
    cliphist)
        case "$2" in ''|*[!0-9]*) exit 2 ;; esac
        # Decode completely before taking ownership. A stale ID must not wipe a selection.
        tmp=$(mktemp "${XDG_RUNTIME_DIR:-/tmp}/zoria-copy.XXXXXXXX") || exit 1
        trap 'rm -f "$tmp"' EXIT
        printf '%s\t\n' "$2" | cliphist decode > "$tmp" || exit 1
        [ -s "$tmp" ] || exit 1
        mime=$(file -b --mime-type -- "$tmp" 2>/dev/null || :)
        case "$mime" in
            image/*) wl-copy --type "$mime" < "$tmp" ;;
            *) wl-copy < "$tmp" ;;
        esac ;;
    none) echo "No clipboard history provider" >&2; exit 1 ;;
    copyq) copyq select "$2" ;;
    klipper) text=$(klip getClipboardHistoryItem int32:"$2" | sed '1s/^   //'); klip setClipboardContents "string:$text" >/dev/null ;;
    esac ;;
delete)
    case "$b" in
    cliphist) printf '%s\t\n' "$2" | cliphist delete ;;
    copyq) copyq remove "$2" ;;
    esac ;;
clear)
    case "$b" in
    cliphist) cliphist wipe ;;
    copyq) copyq eval -- 'while (size() > 0) remove(0)' ;;
    klipper) klip clearClipboardHistory >/dev/null ;;
    esac ;;
esac
