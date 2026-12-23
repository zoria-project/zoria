#!/bin/sh
# catalogue.sh — icon themes and colour schemes from the community catalogue, for Settings → Icons and → Colours
# (ROADMAP 78; the user, 2026-12-10: "installing from inside the settings"). Nothing is fetched until the user opens the
# browser there or presses Install.
#
#   catalogue.sh list icons|colours [SORT] [PAGE] [WORDS]   one page of the catalogue as its own JSON (sort: high, new, down)
#   catalogue.sh install icons URL FILENAME                 download, check and unpack into ~/.local/share/icons
#   catalogue.sh install colours URL FILENAME               download and keep the .colors file(s) in ~/.local/share/color-schemes
#
# What comes from the network is not trusted: a download is capped in size, an archive is listed before it is unpacked
# and refused if any path in it is absolute or climbs out with "..", it is unpacked into a folder of its own with no
# owners or special permissions kept, and only what is recognised (a folder with an index.theme; a *.colors file) is moved
# into place. Nothing in an archive is ever run. An installed theme of the same name is replaced (the old one is put
# back if the new one can not be moved in).
# Prints, on success: "installed<TAB>NAME" a line. On failure: one line on stderr, exit 1.
# ZORIA_CATALOGUE_FILE (the tests): a file on this computer taken in place of the download.
set -u
api="https://api.kde-look.org/ocs/v1/content/data"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
fail() { echo "$*" >&2; exit 1; }
category() { case "$1" in icons) echo 132 ;; colours) echo 112 ;; *) return 1 ;; esac; }

case "${1:-}" in
list)
    cat=$(category "${2:-}") || fail "list icons or colours"
    sort=${3:-high}; page=${4:-0}; words=${5:-}
    case "$sort" in high|new|down|alpha) ;; *) sort=high ;; esac
    case "$page" in ''|*[!0-9]*) page=0 ;; esac
    command -v curl >/dev/null 2>&1 || fail "curl is needed to look at the catalogue"
    # the words go as a field of a GET, so curl does the escaping
    if [ -n "$words" ]; then
        curl -fsS --max-time 25 -G "$api" --data-urlencode "categories=$cat" --data-urlencode "sortmode=$sort" \
            --data-urlencode "page=$page" --data-urlencode "pagesize=18" --data-urlencode "format=json" \
            --data-urlencode "search=$words" || fail "the catalogue did not answer"
    else
        curl -fsS --max-time 25 -G "$api" --data-urlencode "categories=$cat" --data-urlencode "sortmode=$sort" \
            --data-urlencode "page=$page" --data-urlencode "pagesize=18" --data-urlencode "format=json" || fail "the catalogue did not answer"
    fi
    ;;
install)
    kind=${2:-}; url=${3:-}; name=${4:-download}
    category "$kind" >/dev/null || fail "install icons or colours"
    name=$(basename -- "$name" | tr -c 'A-Za-z0-9._+\n-' '_')
    case "$name" in ""|.|..) name=download ;; esac
    work=$(mktemp -d "${TMPDIR:-/tmp}/zoria-catalogue.XXXXXX") || fail "no room for a download"
    [ -n "$work" ] && [ -d "$work" ] || fail "no room for a download"
    trap 'rm -rf -- "$work"' EXIT
    file="$work/$name"
    if [ -n "${ZORIA_CATALOGUE_FILE:-}" ]; then
        cp -- "$ZORIA_CATALOGUE_FILE" "$file" || fail "the test's file could not be read"
    else
        case "$url" in https://*) ;; *) fail "not a download address" ;; esac
        command -v curl >/dev/null 2>&1 || fail "curl is needed to download"
        curl -fsSL --proto '=https' --proto-redir '=https' --max-time 600 --max-filesize 419430400 -o "$file" "$url" || fail "the download failed"
    fi
    [ -s "$file" ] || fail "the download is empty"
    mkdir -p "$work/out"
    # a colour scheme sent as the file itself
    if [ "$kind" = colours ] && head -c 4096 "$file" | grep -q '^\[Colors:'; then
        case "$name" in *.colors) ;; *) name="$name.colors" ;; esac
        mkdir -p "$data/color-schemes" && cp -f -- "$file" "$data/color-schemes/$name" || fail "could not keep the scheme"
        printf 'installed\t%s\n' "${name%.colors}"
        exit 0
    fi
    # an archive: listed first, then unpacked on its own (bsdtar reads zip as well; tar otherwise)
    if command -v bsdtar >/dev/null 2>&1; then tool=bsdtar; else tool=tar; fi
    listing=$("$tool" -tf "$file" 2>/dev/null) || fail "this is not an archive the shell can open"
    if printf '%s\n' "$listing" | grep -qE '(^/|(^|/)\.\.(/|$))'; then fail "the archive has paths that leave its folder: not unpacked"; fi
    "$tool" -xf "$file" -C "$work/out" --no-same-owner --no-same-permissions 2>/dev/null || fail "the archive could not be unpacked"
    # a link out of the archive (an absolute place, or ../ past its own top) is not part of a theme
    find "$work/out" -type l | while IFS= read -r l; do
        case "$(readlink -- "$l")" in /*) rm -f -- "$l"; continue ;; esac
        case "$(realpath -m -- "$l")" in "$(realpath -- "$work/out")"/*) ;; *) rm -f -- "$l" ;; esac
    done
    done_any=""
    if [ "$kind" = icons ]; then
        mkdir -p "$data/icons" || fail "could not make the icons folder"
        # every folder with an index.theme, at most two levels down, is a theme
        for index in "$work/out"/*/index.theme "$work/out"/*/*/index.theme; do
            [ -f "$index" ] || continue
            dir=$(dirname "$index"); theme=$(basename "$dir")
            case "$theme" in .*|"") continue ;; esac
            old="$data/icons/$theme.replaced-by-catalogue"
            [ ! -e "$old" ] || mv -- "$old" "$old.$$" || continue          # one left by a broken run is set aside, not mixed in
            [ -e "$data/icons/$theme" ] && mv -- "$data/icons/$theme" "$old"
            if mv -- "$dir" "$data/icons/$theme"; then
                [ -e "$old" ] && rm -rf -- "$old"
                printf 'installed\t%s\n' "$theme"; done_any=1
            elif [ -e "$old" ]; then mv -- "$old" "$data/icons/$theme"; fi
        done
        [ -n "$done_any" ] || fail "no icon theme was found in the download"
    else
        mkdir -p "$data/color-schemes" || fail "could not make the schemes folder"
        find "$work/out" -type f -name '*.colors' | while IFS= read -r scheme; do
            cp -f -- "$scheme" "$data/color-schemes/$(basename "$scheme")" && printf 'installed\t%s\n' "$(basename "$scheme" .colors)"
        done > "$work/said"
        [ -s "$work/said" ] || fail "no colour scheme was found in the download"
        cat "$work/said"
    fi
    ;;
*)
    fail "usage: catalogue.sh list icons|colours [SORT] [PAGE] [WORDS] | install icons|colours URL FILENAME" ;;
esac
