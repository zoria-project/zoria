#!/bin/sh
# clipboard.sh — clipboard history with whichever backend is available:
# cliphist (+ wl-clipboard), CopyQ (server must be running) or Klipper (D-Bus).
#
#   clipboard.sh backend      -> cliphist | copyq | klipper | none
#   clipboard.sh list         -> "<id><TAB><preview>" per entry, newest first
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
    cliphist) cliphist list | head -n 150 ;;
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
copy)
    case "$b" in
    cliphist) printf '%s\t\n' "$2" | cliphist decode | wl-copy ;;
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
