#!/bin/sh
# cover-art.sh FILE — the picture of the album a sound file belongs to, as a file: prints its path, or nothing.
# For players that say what file plays but name no picture (services/Media.qml asks only then). The picture inside the
# file wins (ffmpeg takes it out once, into $XDG_CACHE_HOME/revish/covers, named by the file's path and time); else
# cover / folder / front / album in the file's own folder. Only sound files: a film has frames, not a cover.
f=${1:-}
[ -f "$f" ] || exit 0
case $(printf %s "${f##*.}" | tr A-Z a-z) in mp3|flac|ogg|opus|m4a|aac|wav|wv|ape|alac|aiff|mka|wma) ;; *) exit 0 ;; esac
cache="${XDG_CACHE_HOME:-$HOME/.cache}/revish/covers"
mkdir -p "$cache"
key=$(printf '%s:%s' "$f" "$(stat -c %Y -- "$f" 2>/dev/null)" | sha1sum | cut -c1-20)
out="$cache/$key.jpg"
[ -s "$out" ] && { printf '%s\n' "$out"; exit 0; }
if [ ! -e "$cache/$key.none" ] && command -v ffmpeg >/dev/null 2>&1; then
    if ffmpeg -v quiet -y -i "$f" -an -map 0:v:0 -frames:v 1 -vf "scale='min(640,iw)':-2" "$cache/.$key.tmp.jpg" 2>/dev/null && [ -s "$cache/.$key.tmp.jpg" ]; then
        mv -f "$cache/.$key.tmp.jpg" "$out"
        printf '%s\n' "$out"
        exit 0
    fi
    rm -f "$cache/.$key.tmp.jpg"
    : > "$cache/$key.none"                       # no picture inside: not asked of ffmpeg again
fi
dir=$(dirname -- "$f")
for n in cover folder front album albumart Cover Folder Front Album AlbumArt; do
    for e in jpg jpeg png webp JPG PNG; do
        [ -f "$dir/$n.$e" ] && { printf '%s\n' "$dir/$n.$e"; exit 0; }
    done
done
exit 0
