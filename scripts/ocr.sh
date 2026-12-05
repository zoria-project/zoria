#!/bin/sh
# ocr.sh — text extraction: pick a region of the screen, read the text in it, put it on the clipboard.
#   ocr.sh [LANGS]      LANGS as tesseract wants them ("eng+pol"); default: every installed language
# Needs tesseract and a language pack (tesseract-data-eng), plus grim + slurp (or spectacle under KWin) and wl-copy.
set -u
note() { notify-send -a "Text extraction" "$1" "${2:-}" 2>/dev/null || true; }
command -v tesseract >/dev/null 2>&1 || { note "tesseract is not installed" "sudo pacman -S --needed tesseract tesseract-data-eng"; exit 1; }
langs=${1:-}
if [ -z "$langs" ]; then
    langs=$(tesseract --list-langs 2>/dev/null | tail -n +2 | grep -vx osd | head -n 6 | paste -sd+ -)
fi
[ -n "$langs" ] || { note "tesseract has no language data" "sudo pacman -S --needed tesseract-data-eng"; exit 1; }
shot=$(mktemp --suffix=.png) || exit 1
trap 'rm -f "$shot"' EXIT
case "$("$(dirname "$0")/../bin/revish-helper" profile backend 2>/dev/null)" in
    labwc|hyprland|wayfire)
        area=$(slurp 2>/dev/null) || exit 0                 # Esc: nothing selected, nothing to do
        grim -g "$area" "$shot" || { note "could not capture the region"; exit 1; } ;;
    *)
        command -v spectacle >/dev/null 2>&1 || { note "spectacle is not installed"; exit 1; }
        spectacle -b -n -r -o "$shot" >/dev/null 2>&1
        [ -s "$shot" ] || exit 0 ;;
esac
# --psm 6: one uniform block of text, which is what a selected region usually is
text=$(tesseract "$shot" - -l "$langs" --psm 6 2>/dev/null | sed -e 's/[[:space:]]*$//' | sed -e :a -e '/^\n*$/{$d;N;ba' -e '}')
[ -n "$text" ] || { note "No text found in that region"; exit 0; }
printf '%s' "$text" | wl-copy 2>/dev/null || { note "could not reach the clipboard (wl-copy)"; exit 1; }
note "Text copied" "$(printf '%s' "$text" | head -c 180)"
