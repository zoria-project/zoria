#!/bin/sh
# ocr.sh — text extraction: pick a region of the screen, read the text in it, put it on the clipboard.
#   ocr.sh [LANGS]         LANGS as tesseract wants them ("eng+pol"); default: your locale's and English
#   ocr.sh --file PICTURE  only print the text in a picture, quietly and out of the way of everything else (the button on a
#                          screenshot's notice: services/ShotText.qml); nothing printed = no text, or no tesseract
# Needs tesseract and a language pack (tesseract-data-eng), plus grim + slurp (or spectacle under KWin) and wl-copy.
set -u
file=""
[ "${1:-}" = "--file" ] && { file=${2:-}; shift; shift 2>/dev/null; [ -s "$file" ] || exit 1; }
note() { [ -n "$file" ] || notify-send -a "Text extraction" "$1" "${2:-}" 2>/dev/null || true; }
command -v tesseract >/dev/null 2>&1 || { note "tesseract is not installed" "sudo pacman -S --needed tesseract tesseract-data-eng"; exit 1; }
langs=${1:-}
if [ -z "$langs" ]; then
    have=$(tesseract --list-langs 2>/dev/null | tail -n +2 | grep -vx osd)
    # the languages of your locale, then English: with every installed one at once one's letters are read as another's
    for l in $(printf '%s\n' "${LC_ALL:-}" "${LANG:-}" "${LC_TIME:-}" "${LC_NUMERIC:-}" "${LC_MONETARY:-}" en | cut -c1-2); do
        case "$l" in
            en) l=eng ;; pl) l=pol ;; de) l=deu ;; fr) l=fra ;; es) l=spa ;; it) l=ita ;; pt) l=por ;; nl) l=nld ;; cs) l=ces ;; sk) l=slk ;;
            uk) l=ukr ;; ru) l=rus ;; be) l=bel ;; lt) l=lit ;; lv) l=lav ;; et) l=est ;; sv) l=swe ;; da) l=dan ;; nb|no) l=nor ;; fi) l=fin ;;
            hu) l=hun ;; ro) l=ron ;; hr) l=hrv ;; sl) l=slv ;; sr) l=srp ;; bg) l=bul ;; el) l=ell ;; tr) l=tur ;; ja) l=jpn ;; ko) l=kor ;;
            zh) l=chi_sim ;; *) continue ;;
        esac
        printf '%s\n' "$have" | grep -qx "$l" || continue
        case "+$langs+" in *"+$l+"*) ;; *) langs="${langs:+$langs+}$l" ;; esac
    done
    [ -n "$langs" ] || langs=$(printf '%s\n' "$have" | head -n 6 | paste -sd+ -)
fi
[ -n "$langs" ] || { note "tesseract has no language data" "sudo pacman -S --needed tesseract-data-eng"; exit 1; }
shot=$(mktemp --suffix=.png) || exit 1
trap 'rm -f "$shot"' EXIT
tidy() { sed -e 's/[[:space:]]*$//' | sed -e :a -e '/^\n*$/{$d;N;ba' -e '}'; }
if [ -n "$file" ]; then
    # letters on a screen are small for tesseract: twice the size reads far better, when ImageMagick is there to do it
    if command -v magick >/dev/null 2>&1 && nice -n 15 timeout 20 magick "$file" -colorspace gray -resize '200%' "$shot" 2>/dev/null; then file=$shot; fi
    # --psm 3: a whole window has columns and blocks of its own
    OMP_THREAD_LIMIT=2 nice -n 15 timeout 60 tesseract "$file" - -l "$langs" --psm 3 2>/dev/null | tidy | cat -s
    exit 0
fi
case "$("$(dirname "$0")/../bin/zoria-helper" profile backend 2>/dev/null)" in
    labwc|hyprland|wayfire)
        area=$(slurp 2>/dev/null) || exit 0                 # Esc: nothing selected, nothing to do
        grim -g "$area" "$shot" || { note "could not capture the region"; exit 1; } ;;
    *)
        command -v spectacle >/dev/null 2>&1 || { note "spectacle is not installed"; exit 1; }
        spectacle -b -n -r -o "$shot" >/dev/null 2>&1
        [ -s "$shot" ] || exit 0 ;;
esac
# --psm 6: one uniform block of text, which is what a selected region usually is
text=$(tesseract "$shot" - -l "$langs" --psm 6 2>/dev/null | tidy)
[ -n "$text" ] || { note "No text found in that region"; exit 0; }
printf '%s' "$text" | wl-copy 2>/dev/null || { note "could not reach the clipboard (wl-copy)"; exit 1; }
note "Text copied" "$(printf '%s' "$text" | head -c 180)"
