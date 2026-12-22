#!/bin/sh
# avatar.sh — your picture for the shell (services/Avatar.qml).
#
#   avatar.sh find [PATH]   print the first readable picture of: PATH, ~/.face, ~/.face.icon, the account's (AccountsService)
#   avatar.sh pick          ask for a picture (INDEX's chooser, else kdialog, else zenity) and print its path; exit 1 when nothing was chosen
#   avatar.sh keep FILE     copy FILE to $XDG_STATE_HOME/zoria/avatar-<time>.<ext> (the shell's own copy: the original may
#                           move or go) and print the copy's path; older copies are removed
#   avatar.sh crop FILE X Y SIDE   the square at (X, Y) of FILE, as the shell's own 1024 px copy (the original is never
#                           touched); prints the copy's path. avatar.sh size FILE prints its width and height.
#   avatar.sh lockface [FILE]      the middle square of FILE, kept beside hyprlock's configuration for the lock screen; without
#                           a FILE the lock screen's picture goes
#
# Nothing here writes ~/.face or the account's picture: those belong to the login screen and to other desktops.
set -eu

state="${XDG_STATE_HOME:-$HOME/.local/state}/zoria"

picture() {   # a file we are willing to show: readable, a picture by its name, not huge
    [ -r "$1" ] && [ -f "$1" ] || return 1
    case "$(printf '%s' "$1" | tr '[:upper:]' '[:lower:]')" in
        *.png|*.jpg|*.jpeg|*.webp|*.svg|*.gif|*.bmp|*/.face|*/.face.icon|/var/lib/accountsservice/icons/*) ;;
        *) return 1 ;;
    esac
    [ "$(wc -c < "$1")" -le 20971520 ]
}

case "${1:-}" in
    find)
        # a test session (ZORIA_TEST) looks only at what it was given: the machine's own pictures would make its
        # screenshots depend on the machine
        if [ -n "${ZORIA_TEST:-}" ]; then set -- find "${2:-}"; else set -- find "${2:-}" "$HOME/.face" "$HOME/.face.icon" "/var/lib/AccountsService/icons/${USER:-}"; fi
        shift
        for f in "$@"; do
            [ -n "$f" ] && picture "$f" && { printf '%s\n' "$f"; exit 0; }
        done
        exit 0 ;;
    pick)
        index="$(dirname "$0")/../bin/zoria-files"            # INDEX chooses when it is built: pictures with thumbnails
        if [ -x "$index" ] && [ -z "${ZORIA_NO_INDEX_PICKER:-}" ]; then
            from="$HOME"; [ -d "$HOME/Pictures" ] && from="$HOME/Pictures"
            "$index" "$from" --choose picture --title "${2:-Your picture}" 2>/dev/null
            exit $?
        fi
        if command -v kdialog >/dev/null 2>&1; then
            # the dialog's own chatter on stderr (toolkit warnings) is not a message for the user: the shell shows what this
            # script says there, under your name
            kdialog --title "${2:-Your picture}" --getopenfilename "$HOME" "image/png image/jpeg image/webp image/svg+xml image/gif image/bmp" 2>/dev/null
        elif command -v zenity >/dev/null 2>&1; then
            zenity --file-selection --title="${2:-Your picture}" --filename="$HOME/" \
                --file-filter="Pictures | *.png *.jpg *.jpeg *.webp *.svg *.gif *.bmp *.PNG *.JPG *.JPEG" 2>/dev/null
        else
            echo "no file dialog: install kdialog or zenity, or type the path in the settings" >&2
            exit 2
        fi ;;
    keep)
        src="${2:-}"
        picture "$src" || { echo "not a picture this shell will show: $src" >&2; exit 1; }
        ext="$(printf '%s' "${src##*.}" | tr '[:upper:]' '[:lower:]')"
        case "$ext" in png|jpg|jpeg|webp|svg|gif|bmp) ;; *) ext=png ;; esac
        mkdir -p "$state"
        dest="$state/avatar-$(date +%s%N).$ext"
        cp -- "$src" "$dest.part" && mv -- "$dest.part" "$dest"
        for old in "$state"/avatar-*; do [ "$old" = "$dest" ] || rm -f -- "$old"; done
        printf '%s\n' "$dest" ;;
    crop|size)
        src="${2:-}"
        picture "$src" || { echo "not a picture this shell will show: $src" >&2; exit 1; }
        tool="$(dirname "$0")/../bin/zoria-imaging"
        [ -x "$tool" ] || { echo "the picture tool is not built (scripts/build-imaging.sh)" >&2; exit 2; }
        if [ "$1" = size ]; then exec "$tool" size "$src"; fi
        mkdir -p "$state"
        dest="$state/avatar-$(date +%s%N).png"
        "$tool" crop "$src" "${3:-0}" "${4:-0}" "${5:-0}" "$dest.part.png" 1024 >/dev/null || { rm -f -- "$dest.part.png"; exit 1; }
        mv -- "$dest.part.png" "$dest"
        for old in "$state"/avatar-*; do [ "$old" = "$dest" ] || rm -f -- "$old"; done
        printf '%s\n' "$dest" ;;
    lockface)
        [ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
        dir="${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}/zoria"      # as scripts/labwc-lock.sh looks for it
        dest="$dir/lock-face.png"
        src="${2:-}"
        tool="$(dirname "$0")/../bin/zoria-imaging"
        size=""
        [ -n "$src" ] && picture "$src" && [ -x "$tool" ] && size=$("$tool" size "$src" 2>/dev/null) || true
        w=${size%% *}; h=${size##* }
        case "$w$h" in ''|*[!0-9]*) rm -f -- "$dest"; exit 0 ;; esac                       # no picture: the name alone
        side=$w; [ "$h" -lt "$w" ] && side=$h
        mkdir -p "$dir"
        if "$tool" crop "$src" $(((w - side) / 2)) $(((h - side) / 2)) "$side" "$dest.part.png" 176 >/dev/null 2>&1; then
            mv -- "$dest.part.png" "$dest"
        else
            rm -f -- "$dest.part.png" "$dest"
        fi ;;
    *)
        sed -n '2,14p' "$0" >&2
        exit 2 ;;
esac
