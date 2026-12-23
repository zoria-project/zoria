#!/bin/sh
# quicklook.sh — the quick look (ROADMAP 29; services/QuickLook.qml): an instant preview of a file, nothing opened in an
# application. This script is the one place that decides what a file is and makes what the preview shows:
#
#   quicklook.sh PATH                 ask the shell to show it (the file manager's action)
#   quicklook.sh --probe PATH [PAGE]  one JSON line: {kind, mime, size, name, pages, duration, preview, text}
#
# kind: image (shown as it is) · text (its first 200 kB) · pdf (page PAGE rendered by pdftoppm into the cache) ·
# video (a frame by ffmpegthumbnailer or ffmpeg, its length by ffprobe) · audio (its length) · folder (what is in it) ·
# other (its type and size). Previews go to $XDG_CACHE_HOME/zoria/quicklook, named after the file's path, size and time,
# so a changed file is rendered again and nothing is written beside the file itself.
set -u
LC_ALL=C; export LC_ALL
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
json() { printf '%s' "$1" | sed 's/\\/\\\\/g; s/"/\\"/g; s/	/\\t/g' | tr -d '\r\000-\010\013\014\016-\037' | awk 'BEGIN { ORS = "\\n" } { print }' | sed 's/\\n$//'; }

if [ "${1:-}" != "--probe" ]; then
    [ $# -gt 0 ] || { echo "usage: quicklook.sh PATH | --probe PATH [PAGE]" >&2; exit 2; }
    p=$(realpath -- "$1") || exit 1
    qs -p "$root" ipc call quicklook open "$p" >/dev/null 2>&1 || { echo "quicklook.sh: the shell does not answer" >&2; exit 1; }
    exit 0
fi
f=${2:-}; page=${3:-1}
[ -e "$f" ] || { printf '{"kind":"missing","name":"%s"}\n' "$(json "$(basename -- "$f")")"; exit 1; }
name=$(basename -- "$f")
case "$page" in ''|*[!0-9]*) page=1 ;; esac
cache="${XDG_CACHE_HOME:-$HOME/.cache}/zoria/quicklook"
if [ -d "$f" ]; then
    n=$(find "$f" -mindepth 1 -maxdepth 1 2>/dev/null | wc -l)
    list=$(cd -- "$f" && ls -1Ap --group-directories-first 2>/dev/null | head -n 200)
    printf '{"kind":"folder","mime":"inode/directory","size":%s,"name":"%s","pages":0,"duration":0,"preview":"","text":"%s"}\n' "$n" "$(json "$name")" "$(json "$list")"
    exit 0
fi
# a pipe, a socket or a device is named and never read: reading one waits for ever
[ -f "$f" ] || { printf '{"kind":"other","mime":"%s","size":0,"name":"%s","pages":0,"page":1,"duration":0,"preview":"","text":""}\n' "$(json "$(file -Lb --mime-type -- "$f" 2>/dev/null)")" "$(json "$name")"; exit 0; }
number() { case "$1" in ''|*[!0-9]*) echo "$2" ;; *) echo "$1" ;; esac; }
size=$(stat -Lc %s -- "$f" 2>/dev/null || echo 0)
mime=$(file -Lb --mime-type -- "$f" 2>/dev/null || echo application/octet-stream)
key=$(printf '%s|%s|%s' "$(realpath -- "$f")" "$size" "$(stat -c %Y -- "$f" 2>/dev/null)" | sha1sum | cut -c1-20)
kind=other; pages=0; duration=0; preview=""; text=""
case "$mime" in
    # the pictures Qt draws itself; any other image type has no preview (file calls many a blob an image)
    image/png|image/jpeg|image/gif|image/webp|image/svg+xml|image/bmp|image/x-ms-bmp|image/vnd.microsoft.icon|image/x-icon|image/tiff|image/avif) kind=image; preview=$f ;;
    image/*) kind=other ;;
    application/pdf)
        kind=pdf
        pages=$(pdfinfo -- "$f" 2>/dev/null | awk '/^Pages:/ { print $2; exit }'); pages=$(number "$pages" 1)
        [ "$page" -gt "$pages" ] && page=$pages
        [ "$page" -lt 1 ] && page=1
        preview="$cache/$key-p$page.png"
        if [ ! -s "$preview" ]; then
            mkdir -p "$cache"
            pdftoppm -png -r 110 -f "$page" -l "$page" -singlefile -- "$f" "$cache/$key-p$page" 2>/dev/null || preview=""
        fi ;;
    video/*)
        kind=video
        duration=$(ffprobe -v error -show_entries format=duration -of csv=p=0 -- "$f" 2>/dev/null | cut -d. -f1); duration=$(number "$duration" 0)
        preview="$cache/$key.png"
        if [ ! -s "$preview" ]; then
            mkdir -p "$cache"
            ffmpegthumbnailer -i "$f" -o "$preview" -s 1024 -t 10% >/dev/null 2>&1 \
                || ffmpeg -v error -y -i "$f" -frames:v 1 "$preview" >/dev/null 2>&1 || preview=""
        fi ;;
    audio/*)
        kind=audio
        duration=$(ffprobe -v error -show_entries format=duration -of csv=p=0 -- "$f" 2>/dev/null | cut -d. -f1); duration=$(number "$duration" 0) ;;
    *)
        enc=$(file -Lb --mime-encoding -- "$f" 2>/dev/null)
        case "$mime:$enc" in
            text/*:*|*:us-ascii|*:utf-8|application/json:*|application/xml:*|application/javascript:*|application/x-shellscript:*|application/toml:*|application/x-yaml:*)
                [ "$enc" = binary ] || kind=text ;;
        esac
        [ "$size" = 0 ] && kind=text ;;
esac
[ "$kind" = text ] && text=$(head -c 200000 -- "$f" 2>/dev/null | iconv -f utf-8 -t utf-8 -c 2>/dev/null)
[ -n "$preview" ] && [ ! -s "$preview" ] && preview=""
printf '{"kind":"%s","mime":"%s","size":%s,"name":"%s","pages":%s,"page":%s,"duration":%s,"preview":"%s","text":"%s"}\n' \
    "$kind" "$(json "$mime")" "$size" "$(json "$name")" "$pages" "$page" "$duration" "$(json "$preview")" "$(json "$text")"
